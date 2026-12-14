import { createHash } from 'node:crypto';
import {
  existsSync,
  mkdirSync,
  readdirSync,
  readFileSync,
  renameSync,
  rmSync,
  watch,
  writeFileSync,
} from 'node:fs';
import { dirname, join, resolve } from 'node:path';

const SKILL_NAME_RE = /^[a-z0-9][a-z0-9-]{0,63}$/;
const REF_FILENAME_RE = /^[a-z0-9][a-z0-9._-]{0,63}\.md$/i;
const SCRIPT_FILENAME_RE = /^[a-z0-9][a-z0-9._-]{0,63}\.(?:m?js)$/i;
const PACKAGE_PATH_RE = /^[a-z0-9][a-z0-9-]{0,63}\/[a-z0-9][a-z0-9._-]{0,31}\.json$/i;
const SHA256_RE = /^[a-f0-9]{64}$/i;
const ALLOWED_TRUST_TIERS = new Set(['official', 'verified']);
const DEFAULT_SCAN_TTL_MS = 1500;
const DEFAULT_STALE_DAYS = 45;
const MARKETPLACE_FETCH_TIMEOUT_MS = 5000;
const PACKAGE_FETCH_TIMEOUT_MS = 15000;

function normalizePermissions(rawPerms) {
  const arr = Array.isArray(rawPerms)
    ? rawPerms
    : typeof rawPerms === 'string' && rawPerms.trim()
      ? [rawPerms]
      : [];
  const norm = new Set();
  for (const item of arr) {
    const clean = String(item || '').trim().toLowerCase();
    if (clean === 'read' || clean === 'write') {
      norm.add(clean);
    }
  }
  if (norm.has('write')) {
    norm.add('read');
  }
  if (norm.size === 0) {
    norm.add('read');
  }
  return ['read', ...(norm.has('write') ? ['write'] : [])];
}

function normalizeAuth(rawAuth) {
  const clean = String(rawAuth || '').trim().toLowerCase();
  if (clean === 'required' || clean === 'optional' || clean === 'none') {
    return clean;
  }
  return 'none';
}

function normalizeAntiBot(rawAntiBot) {
  const clean = String(rawAntiBot || '').trim().toLowerCase();
  return clean === 'strict' ? 'strict' : 'none';
}

export function computeSkillHealth(record, { lastVerifiedAt = '', nowMs = Date.now(), staleDays = DEFAULT_STALE_DAYS } = {}) {
  const rec = record && typeof record === 'object' ? record : {};
  const successCount = Number.isFinite(Number(rec.successCount)) ? Math.max(0, Math.trunc(Number(rec.successCount))) : 0;
  const failureCount = Number.isFinite(Number(rec.failureCount)) ? Math.max(0, Math.trunc(Number(rec.failureCount))) : 0;
  const lastSuccessAt = Number.isFinite(Number(rec.lastSuccessAt)) ? Number(rec.lastSuccessAt) : 0;
  const lastFailureAt = Number.isFinite(Number(rec.lastFailureAt)) ? Number(rec.lastFailureAt) : 0;
  const lastError = typeof rec.lastError === 'string' ? rec.lastError : '';
  const resolvedVerifiedAt = String(rec.lastVerifiedAt || lastVerifiedAt || '').trim();
  const parsedVerifiedMs = resolvedVerifiedAt ? Date.parse(resolvedVerifiedAt) : NaN;
  const staleCutoffMs = staleDays * 24 * 60 * 60 * 1000;

  let status = 'unknown';
  if (failureCount > 0 && lastFailureAt >= lastSuccessAt) {
    status = 'degraded';
  } else {
    const latestOkMs = Math.max(
      lastSuccessAt || 0,
      Number.isFinite(parsedVerifiedMs) ? parsedVerifiedMs : 0,
    );
    if (latestOkMs > 0) {
      status = nowMs - latestOkMs > staleCutoffMs ? 'stale' : 'healthy';
    }
  }

  return {
    status,
    successCount,
    failureCount,
    ...(lastSuccessAt ? { lastSuccessAt } : {}),
    ...(lastFailureAt ? { lastFailureAt } : {}),
    ...(lastError ? { lastError } : {}),
    ...(resolvedVerifiedAt ? { lastVerifiedAt: resolvedVerifiedAt } : {}),
  };
}

function stripQuotes(value) {
  const s = String(value || '').trim();
  if (
    (s.startsWith('"') && s.endsWith('"') && s.length >= 2) ||
    (s.startsWith("'") && s.endsWith("'") && s.length >= 2)
  ) {
    return s.slice(1, -1);
  }
  return s;
}

function parseInlineArray(raw) {
  const trimmed = String(raw || '').trim();
  if (!trimmed.startsWith('[') || !trimmed.endsWith(']')) return null;
  const inner = trimmed.slice(1, -1).trim();
  if (!inner) return [];
  return inner
    .split(',')
    .map((item) => stripQuotes(item))
    .filter(Boolean);
}

/**
 * Parse lightweight YAML frontmatter from a SKILL.md string.
 * Supports scalar fields (`name`, `description`, `whenToUse`) and `domains`
 * as inline arrays (`["a.com", "b.com"]`), multiline YAML lists, or a string.
 */
export function parseSkillFrontmatter(markdown) {
  const src = String(markdown || '').replace(/^\uFEFF/, '');
  const match = src.match(/^---\r?\n([\s\S]*?)\r?\n---(?:\r?\n|$)/);
  if (!match) return {};

  const lines = match[1].split(/\r?\n/);
  const result = {};

  for (let i = 0; i < lines.length; i++) {
    const line = lines[i];
    if (!line || /^\s*#/.test(line)) continue;
    const kv = line.match(/^([A-Za-z0-9_-]+):\s*(.*)$/);
    if (!kv) continue;

    const key = kv[1];
    let val = kv[2].trim();

    if (key === 'domains' || key === 'permissions') {
      const inline = parseInlineArray(val);
      if (inline !== null) {
        result[key] = inline;
        continue;
      }
      if (val === '') {
        const list = [];
        while (i + 1 < lines.length) {
          const next = lines[i + 1];
          const item = next.match(/^\s*-\s+(.+?)\s*$/);
          if (!item) break;
          list.push(stripQuotes(item[1]));
          i++;
        }
        result[key] = list;
        continue;
      }
      result[key] = [stripQuotes(val)].filter(Boolean);
      continue;
    }

    if (val === '|-' || val === '|' || val === '>-' || val === '>') {
      const folded = val.startsWith('>');
      const block = [];
      while (i + 1 < lines.length) {
        const next = lines[i + 1];
        if (!/^\s+/.test(next) && next.trim() !== '') break;
        block.push(next.trim());
        i++;
      }
      result[key] = (folded ? block.join(' ') : block.join('\n')).trim();
      continue;
    }

    result[key] = stripQuotes(val);
  }

  return result;
}

/**
 * Normalize a URL or hostname to lowercase host without scheme, port, path, or trailing dot.
 * Rejects non-http(s) URLs cleanly by returning "".
 */
export function normalizeHost(input) {
  const raw = String(input || '').trim();
  if (!raw) return '';
  let host = '';
  if (raw.includes('://')) {
    try {
      const parsed = new URL(raw);
      if (parsed.protocol !== 'http:' && parsed.protocol !== 'https:') {
        return '';
      }
      host = parsed.hostname;
    } catch {
      return '';
    }
  } else {
    const bare = raw.replace(/^[*]\./, '*.').split('/')[0].split('?')[0].split('#')[0];
    host = bare.replace(/:\d+$/, '');
  }
  return host.toLowerCase().replace(/\.+$/, '');
}

/**
 * Score how well `hostname` matches a declared domain `pattern`:
 * - Exact match: 100
 * - `www.`-stripped equivalence: 90
 * - Subdomain dot-boundary match (`*.example.com` or apex `example.com` matching `sub.example.com`): 80
 * - Non-match / non-http(s): 0
 */
export function matchDomainPattern(urlOrHost, pattern) {
  const host = normalizeHost(urlOrHost);
  if (!host) return 0;

  const rawPat = String(pattern || '').trim().toLowerCase().replace(/\.+$/, '');
  if (!rawPat) return 0;

  const isWildcard = rawPat.startsWith('*.');
  const pat = normalizeHost(isWildcard ? rawPat.slice(2) : rawPat);
  if (!pat) return 0;

  if (!isWildcard && host === pat) return 100;

  const bareHost = host.startsWith('www.') ? host.slice(4) : host;
  const barePat = pat.startsWith('www.') ? pat.slice(4) : pat;
  if (!isWildcard && bareHost === barePat) return 90;

  if (isWildcard) {
    return host.endsWith('.' + pat) ? 80 : 0;
  }

  if (bareHost === pat || host.endsWith('.' + pat)) {
    return 80;
  }
  return 0;
}

function scanSkillRoot(rootDir, sourceKind) {
  if (!rootDir || !existsSync(rootDir)) return [];
  const entries = [];
  let dirItems;
  try {
    dirItems = readdirSync(rootDir, { withFileTypes: true });
  } catch {
    return [];
  }

  for (const item of dirItems) {
    if (!item.isDirectory() && !item.isSymbolicLink()) continue;
    const skillDir = join(rootDir, item.name);
    const skillMdPath = join(skillDir, 'SKILL.md');
    if (!existsSync(skillMdPath)) continue;

    let raw;
    try {
      raw = readFileSync(skillMdPath, 'utf8');
    } catch {
      continue;
    }
    const fm = parseSkillFrontmatter(raw);
    const domains = Array.isArray(fm.domains) ? fm.domains.filter(Boolean) : [];
    if (domains.length === 0) continue;

    const scriptsDir = join(skillDir, 'scripts');
    const scripts = [];
    if (existsSync(scriptsDir)) {
      try {
        for (const sItem of readdirSync(scriptsDir, { withFileTypes: true })) {
          if (!sItem.isFile() && !sItem.isSymbolicLink()) continue;
          if (!SCRIPT_FILENAME_RE.test(sItem.name)) continue;
          scripts.push({
            name: sItem.name,
            path: resolve(join(scriptsDir, sItem.name)),
          });
        }
        scripts.sort((a, b) => a.name.localeCompare(b.name));
      } catch {
        // Ignore unreadable scripts directory.
      }
    }

    const permissions = normalizePermissions(fm.permissions);
    const auth = normalizeAuth(fm.auth);
    const antiBot = normalizeAntiBot(fm.antiBot);
    const lastVerifiedAt = String(fm.lastVerifiedAt || '').trim();
    let installedMeta = null;
    const installedMetaPath = join(skillDir, '.installed.json');
    if (existsSync(installedMetaPath)) {
      try {
        installedMeta = JSON.parse(readFileSync(installedMetaPath, 'utf8'));
      } catch {
        installedMeta = null;
      }
    }

    entries.push({
      name: (fm.name || item.name).trim(),
      description: String(fm.description || '').trim(),
      whenToUse: String(fm.whenToUse || '').trim(),
      domains,
      permissions,
      hasWritePermission: permissions.includes('write'),
      auth,
      antiBot,
      lastVerifiedAt,
      installedVersion:
        typeof installedMeta?.version === 'string' ? installedMeta.version : null,
      installedSha256:
        typeof installedMeta?.sha256 === 'string' ? installedMeta.sha256 : null,
      trustTier:
        typeof installedMeta?.trustTier === 'string' ? installedMeta.trustTier : 'local',
      path: resolve(skillMdPath),
      dir: resolve(skillDir),
      scripts,
      source: sourceKind,
    });
  }
  return entries;
}

export class SiteSkillRegistry {
  constructor(options = {}) {
    this.userSkillsDir = options.userSkillsDir ? resolve(options.userSkillsDir) : '';
    this.extraSkillDirs = Array.isArray(options.extraSkillDirs)
      ? options.extraSkillDirs.filter(Boolean).map((d) => resolve(d))
      : [];
    this.marketplaceSeedPath = options.marketplaceSeedPath
      ? resolve(options.marketplaceSeedPath)
      : '';
    this.marketplaceCachePath = options.marketplaceCachePath
      ? resolve(options.marketplaceCachePath)
      : '';
    this.marketplaceUrl = String(options.marketplaceUrl || '').trim();
    this.marketplaceBasePackageUrl = String(options.marketplaceBasePackageUrl || '')
      .trim()
      .replace(/\/+$/, '');
    this.marketplaceFile = options.marketplaceFile ? resolve(options.marketplaceFile) : '';
    this.healthFilePath = options.healthFilePath
      ? resolve(options.healthFilePath)
      : this.userSkillsDir
        ? join(dirname(this.userSkillsDir), 'skill-health.json')
        : '';
    this.staleDays =
      Number.isFinite(Number(options.staleDays)) && Number(options.staleDays) > 0
        ? Number(options.staleDays)
        : DEFAULT_STALE_DAYS;
    this.scanTtlMs =
      Number.isFinite(options.scanTtlMs) && options.scanTtlMs > 0
        ? options.scanTtlMs
        : DEFAULT_SCAN_TTL_MS;
    this.logger = options.logger;

    this.cachedLocal = null;
    this.cachedAt = 0;
    this.marketplaceCatalog = [];
    this.marketplaceEtag = '';
    this.healthMap = {};
    this.listeners = new Set();
    this.watcher = null;
    this.disposed = false;

    this.#loadHealthSync();
    this.#loadMarketplaceSync();
    this.#startWatcher();
    void this.refreshMarketplace();
  }

  onChange(fn) {
    if (typeof fn !== 'function') return () => {};
    this.listeners.add(fn);
    return () => {
      this.listeners.delete(fn);
    };
  }

  invalidate() {
    this.cachedLocal = null;
    this.cachedAt = 0;
  }

  dispose() {
    this.disposed = true;
    if (this.watcher) {
      try {
        this.watcher.close();
      } catch {
        // Ignore watcher shutdown errors.
      }
      this.watcher = null;
    }
    this.listeners.clear();
  }

  #emitChange(detail) {
    for (const listener of [...this.listeners]) {
      try {
        listener(detail);
      } catch {
        // Isolate subscriber errors.
      }
    }
  }

  #startWatcher() {
    if (!this.userSkillsDir) return;
    try {
      mkdirSync(this.userSkillsDir, { recursive: true });
      this.watcher = watch(this.userSkillsDir, { recursive: false }, () => {
        if (this.disposed) return;
        this.invalidate();
        this.#emitChange({ type: 'local-skills-changed' });
      });
      this.watcher.unref?.();
    } catch {
      this.watcher = null;
    }
  }

  #parseCatalogPayload(parsed) {
    const rawSkills = Array.isArray(parsed) ? parsed : parsed?.skills;
    if (!Array.isArray(rawSkills)) return null;
    const basePackageUrl =
      typeof parsed?.basePackageUrl === 'string'
        ? parsed.basePackageUrl.trim().replace(/\/+$/, '')
        : '';
    const etag = typeof parsed?.etag === 'string' ? parsed.etag.trim() : '';

    const skills = [];
    for (const raw of rawSkills) {
      if (!raw || typeof raw !== 'object') continue;
      const skillName = String(raw.name || raw.slug || '').trim();
      const slug = String(raw.slug || raw.name || '').trim();
      if (!SKILL_NAME_RE.test(slug)) continue;
      if (!Array.isArray(raw.domains) || raw.domains.length === 0) continue;

      const hasInline = typeof raw.skillMd === 'string';
      const hasRemote =
        typeof raw.packagePath === 'string' &&
        PACKAGE_PATH_RE.test(raw.packagePath) &&
        typeof raw.sha256 === 'string' &&
        SHA256_RE.test(raw.sha256);
      if (!hasInline && !hasRemote) continue;

      skills.push({
        ...raw,
        name: slug,
        displayName: skillName,
        slug,
        trustTier: String(raw.trustTier || (hasInline ? 'official' : 'community')).toLowerCase(),
        version: typeof raw.version === 'string' ? raw.version : null,
        sha256: typeof raw.sha256 === 'string' ? raw.sha256.toLowerCase() : null,
        packagePath: typeof raw.packagePath === 'string' ? raw.packagePath : null,
      });
    }
    return { skills, basePackageUrl, etag };
  }

  #readCatalogFile(filePath) {
    if (!filePath || !existsSync(filePath)) return null;
    try {
      const parsed = JSON.parse(readFileSync(filePath, 'utf8'));
      return this.#parseCatalogPayload(parsed);
    } catch {
      return null;
    }
  }

  #loadMarketplaceSync() {
    const candidates = [
      this.marketplaceFile,
      this.marketplaceCachePath,
      this.marketplaceSeedPath,
    ].filter(Boolean);

    for (const candidate of candidates) {
      const catalog = this.#readCatalogFile(candidate);
      if (catalog) {
        this.marketplaceCatalog = catalog.skills;
        if (catalog.basePackageUrl) {
          this.marketplaceBasePackageUrl = catalog.basePackageUrl;
        }
        if (catalog.etag) {
          this.marketplaceEtag = catalog.etag;
        }
        return;
      }
    }
    this.marketplaceCatalog = [];
  }

  async refreshMarketplace() {
    if (!this.marketplaceUrl || this.disposed) return false;
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), MARKETPLACE_FETCH_TIMEOUT_MS);
    timer.unref?.();
    try {
      const headers = this.marketplaceEtag
        ? { 'If-None-Match': this.marketplaceEtag }
        : undefined;
      const res = await fetch(this.marketplaceUrl, { headers, signal: ctrl.signal });
      if (res.status === 304) return true;
      if (!res.ok) return false;
      const parsed = await res.json();
      const catalog = this.#parseCatalogPayload(parsed);
      if (!catalog) return false;

      const etag = String(res.headers.get('etag') || '').trim();
      this.marketplaceCatalog = catalog.skills;
      if (catalog.basePackageUrl) {
        this.marketplaceBasePackageUrl = catalog.basePackageUrl;
      }
      if (etag) {
        this.marketplaceEtag = etag;
      }
      if (this.marketplaceCachePath) {
        try {
          mkdirSync(dirname(this.marketplaceCachePath), { recursive: true });
          writeFileSync(
            this.marketplaceCachePath,
            JSON.stringify(
              {
                version: 1,
                etag: this.marketplaceEtag,
                basePackageUrl: this.marketplaceBasePackageUrl,
                skills: catalog.skills,
              },
              null,
              2,
            ),
            'utf8',
          );
        } catch {
          // Ignore non-fatal cache write errors.
        }
      }
      this.#emitChange({ type: 'marketplace-refreshed' });
      return true;
    } catch {
      return false;
    } finally {
      clearTimeout(timer);
    }
  }

  #loadHealthSync() {
    if (!this.healthFilePath || !existsSync(this.healthFilePath)) {
      this.healthMap = {};
      return;
    }
    try {
      const parsed = JSON.parse(readFileSync(this.healthFilePath, 'utf8'));
      const skills = parsed?.skills && typeof parsed.skills === 'object' ? parsed.skills : {};
      this.healthMap = skills;
    } catch {
      this.healthMap = {};
    }
  }

  #saveHealthSync() {
    if (!this.healthFilePath) return;
    try {
      mkdirSync(dirname(this.healthFilePath), { recursive: true });
      writeFileSync(
        this.healthFilePath,
        JSON.stringify({ version: 1, skills: this.healthMap }, null, 2),
        'utf8',
      );
    } catch {
      // Non-fatal persistence error.
    }
  }

  recordSkillHealth(skillName, { ok = true, error = '', verifiedAt = '' } = {}) {
    const cleanName = String(skillName || '').trim();
    if (!SKILL_NAME_RE.test(cleanName)) {
      const err = new Error('invalid skill name');
      err.statusCode = 400;
      throw err;
    }
    const now = Date.now();
    const prev = this.healthMap[cleanName] && typeof this.healthMap[cleanName] === 'object'
      ? { ...this.healthMap[cleanName] }
      : { successCount: 0, failureCount: 0 };

    if (ok) {
      prev.successCount = (Number(prev.successCount) || 0) + 1;
      prev.lastSuccessAt = now;
      prev.lastVerifiedAt = verifiedAt || new Date(now).toISOString().slice(0, 10);
      delete prev.lastError;
    } else {
      prev.failureCount = (Number(prev.failureCount) || 0) + 1;
      prev.lastFailureAt = now;
      prev.lastError = String(error || 'execution_failed').slice(0, 240);
    }

    this.healthMap[cleanName] = prev;
    this.#saveHealthSync();
    this.invalidate();
    const health = computeSkillHealth(prev, {
      lastVerifiedAt: prev.lastVerifiedAt || '',
      staleDays: this.staleDays,
    });
    this.#emitChange({ type: 'skill-health-updated', name: cleanName, health });
    return health;
  }

  getLocalSkills() {
    const now = Date.now();
    if (this.cachedLocal && now - this.cachedAt < this.scanTtlMs) {
      return this.cachedLocal;
    }

    const byName = new Map();
    const roots = [];
    if (this.userSkillsDir) {
      roots.push({ dir: this.userSkillsDir, kind: 'user' });
    }
    for (const extra of this.extraSkillDirs) {
      if (extra && extra !== this.userSkillsDir) {
        roots.push({ dir: extra, kind: 'extra' });
      }
    }

    for (const root of roots) {
      for (const entry of scanSkillRoot(root.dir, root.kind)) {
        if (!byName.has(entry.name)) {
          byName.set(entry.name, entry);
        }
      }
    }

    const list = [...byName.values()];
    this.cachedLocal = list;
    this.cachedAt = now;
    return list;
  }

  #catalogMap() {
    const map = new Map();
    for (const s of this.marketplaceCatalog) {
      map.set(s.name, s);
    }
    return map;
  }

  #buildLocalSkillView(skill, marketEntry, score = 0) {
    const permissions = normalizePermissions(skill.permissions);
    const auth = normalizeAuth(skill.auth);
    const antiBot = normalizeAntiBot(skill.antiBot);
    const health = computeSkillHealth(this.healthMap[skill.name], {
      lastVerifiedAt: skill.lastVerifiedAt || '',
      staleDays: this.staleDays,
    });
    const latestVersion = marketEntry?.version || null;
    const latestSha256 = marketEntry?.sha256 || null;
    const updateAvailable = Boolean(
      skill.installedVersion &&
        ((latestVersion && latestVersion !== skill.installedVersion) ||
          (latestSha256 && skill.installedSha256 && latestSha256 !== skill.installedSha256)),
    );
    return {
      name: skill.name,
      description: skill.description,
      domains: skill.domains,
      permissions,
      hasWritePermission: permissions.includes('write'),
      auth,
      antiBot,
      lastVerifiedAt: skill.lastVerifiedAt || health.lastVerifiedAt || '',
      installedVersion: skill.installedVersion || null,
      latestVersion,
      updateAvailable,
      trustTier: skill.trustTier || 'local',
      health,
      source: 'local',
      installed: true,
      path: skill.path,
      scripts: skill.scripts || [],
      ...(score > 0 ? { score } : {}),
    };
  }

  listInstalledSkills() {
    const marketMap = this.#catalogMap();
    return this.getLocalSkills().map((skill) =>
      this.#buildLocalSkillView(skill, marketMap.get(skill.name)),
    );
  }

  matchUrl(url) {
    const host = normalizeHost(url);
    if (!host) return [];

    const matched = [];
    const seenNames = new Set();
    const marketMap = this.#catalogMap();

    const bestScore = (domains) => {
      let top = 0;
      for (const pattern of domains) {
        const score = matchDomainPattern(host, pattern);
        if (score > top) top = score;
      }
      return top;
    };

    for (const skill of this.getLocalSkills()) {
      const score = bestScore(skill.domains);
      if (score <= 0 || seenNames.has(skill.name)) continue;
      seenNames.add(skill.name);
      matched.push(this.#buildLocalSkillView(skill, marketMap.get(skill.name), score));
    }

    for (const skill of this.marketplaceCatalog) {
      if (seenNames.has(skill.name)) continue;
      const score = bestScore(skill.domains);
      if (score <= 0) continue;
      seenNames.add(skill.name);
      const fm = skill.skillMd ? parseSkillFrontmatter(skill.skillMd) : {};
      const permissions = normalizePermissions(skill.permissions || fm.permissions);
      const auth = normalizeAuth(skill.auth || fm.auth);
      const antiBot = normalizeAntiBot(skill.antiBot || fm.antiBot);
      const lastVerifiedAt = String(skill.lastVerifiedAt || fm.lastVerifiedAt || '').trim();
      const health = computeSkillHealth(null, {
        lastVerifiedAt,
        staleDays: this.staleDays,
      });
      matched.push({
        name: skill.name,
        description: String(skill.description || '').trim(),
        domains: skill.domains,
        permissions,
        hasWritePermission: permissions.includes('write'),
        auth,
        antiBot,
        lastVerifiedAt,
        installedVersion: null,
        latestVersion: skill.version || null,
        updateAvailable: false,
        trustTier: skill.trustTier || 'official',
        health,
        source: 'marketplace',
        installed: false,
        score,
      });
    }

    matched.sort((a, b) => {
      if (a.installed !== b.installed) return a.installed ? -1 : 1;
      if (a.score !== b.score) return b.score - a.score;
      return a.name.localeCompare(b.name);
    });

    return matched;
  }

  async #resolveEntryFiles(cleanName, entry) {
    if (typeof entry.skillMd === 'string') {
      return {
        skillMd: entry.skillMd,
        references: entry.references && typeof entry.references === 'object' ? entry.references : {},
        scripts: entry.scripts && typeof entry.scripts === 'object' ? entry.scripts : {},
        sha256: entry.sha256 || '',
      };
    }

    if (!ALLOWED_TRUST_TIERS.has(String(entry.trustTier || '').toLowerCase())) {
      const err = new Error(`untrusted marketplace skill: ${cleanName}`);
      err.statusCode = 403;
      throw err;
    }
    if (!this.marketplaceBasePackageUrl || !entry.packagePath || !PACKAGE_PATH_RE.test(entry.packagePath)) {
      const err = new Error(`invalid remote package metadata for ${cleanName}`);
      err.statusCode = 400;
      throw err;
    }

    const downloadUrl = `${this.marketplaceBasePackageUrl}/${entry.packagePath}`;
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), PACKAGE_FETCH_TIMEOUT_MS);
    timer.unref?.();
    let rawText;
    try {
      const res = await fetch(downloadUrl, { signal: ctrl.signal });
      if (!res.ok) {
        const err = new Error(`failed to fetch skill package (${res.status})`);
        err.statusCode = 502;
        throw err;
      }
      rawText = await res.text();
    } finally {
      clearTimeout(timer);
    }

    const actualSha = createHash('sha256').update(rawText, 'utf8').digest('hex').toLowerCase();
    if (!entry.sha256 || actualSha !== entry.sha256.toLowerCase()) {
      const err = new Error(`integrity mismatch for ${cleanName}`);
      err.statusCode = 422;
      throw err;
    }

    let pkg;
    try {
      pkg = JSON.parse(rawText);
    } catch {
      const err = new Error(`invalid JSON package for ${cleanName}`);
      err.statusCode = 422;
      throw err;
    }

    const rawFiles = pkg?.files;
    if (!rawFiles || typeof rawFiles !== 'object' || typeof rawFiles['SKILL.md'] !== 'string') {
      const err = new Error(`package missing SKILL.md for ${cleanName}`);
      err.statusCode = 422;
      throw err;
    }

    const references = {};
    const scripts = {};
    for (const [relPath, content] of Object.entries(rawFiles)) {
      if (relPath === 'SKILL.md') continue;
      if (relPath.includes('..')) {
        const err = new Error(`unsafe file path in package: ${relPath}`);
        err.statusCode = 422;
        throw err;
      }
      if (relPath.startsWith('references/')) {
        const refName = relPath.slice('references/'.length);
        if (!REF_FILENAME_RE.test(refName)) {
          const err = new Error(`invalid reference filename: ${refName}`);
          err.statusCode = 422;
          throw err;
        }
        references[refName] = String(content ?? '');
      } else if (relPath.startsWith('scripts/')) {
        const scriptName = relPath.slice('scripts/'.length);
        if (!SCRIPT_FILENAME_RE.test(scriptName)) {
          const err = new Error(`invalid script filename: ${scriptName}`);
          err.statusCode = 422;
          throw err;
        }
        scripts[scriptName] = String(content ?? '');
      } else {
        const err = new Error(`disallowed file path in package: ${relPath}`);
        err.statusCode = 422;
        throw err;
      }
    }

    return {
      skillMd: rawFiles['SKILL.md'],
      references,
      scripts,
      sha256: actualSha,
    };
  }

  async installMarketplaceSkill(skillName) {
    const cleanName = String(skillName || '').trim();
    if (!SKILL_NAME_RE.test(cleanName)) {
      const err = new Error('invalid skill name');
      err.statusCode = 400;
      throw err;
    }
    if (!this.userSkillsDir) {
      const err = new Error('userSkillsDir is not configured');
      err.statusCode = 500;
      throw err;
    }

    const entry = this.marketplaceCatalog.find((item) => item.name === cleanName);
    if (!entry) {
      const err = new Error(`marketplace skill not found: ${cleanName}`);
      err.statusCode = 404;
      throw err;
    }

    const resolvedFiles = await this.#resolveEntryFiles(cleanName, entry);

    mkdirSync(this.userSkillsDir, { recursive: true });
    const stageDir = join(
      this.userSkillsDir,
      `.tmp-${cleanName}-${Date.now()}-${Math.random().toString(16).slice(2, 8)}`,
    );
    const targetDir = join(this.userSkillsDir, cleanName);
    const backupDir = join(
      this.userSkillsDir,
      `.bak-${cleanName}-${Date.now()}-${Math.random().toString(16).slice(2, 8)}`,
    );

    const installedScripts = [];
    try {
      mkdirSync(stageDir, { recursive: true });
      writeFileSync(join(stageDir, 'SKILL.md'), resolvedFiles.skillMd, 'utf8');

      const refs = Object.entries(resolvedFiles.references || {});
      if (refs.length > 0) {
        const refsDir = join(stageDir, 'references');
        mkdirSync(refsDir, { recursive: true });
        for (const [refName, content] of refs) {
          if (!REF_FILENAME_RE.test(refName) || refName.includes('..')) {
            const err = new Error(`invalid reference filename: ${refName}`);
            err.statusCode = 400;
            throw err;
          }
          writeFileSync(join(refsDir, refName), String(content ?? ''), 'utf8');
        }
      }

      const scripts = Object.entries(resolvedFiles.scripts || {});
      if (scripts.length > 0) {
        const scriptsDir = join(stageDir, 'scripts');
        mkdirSync(scriptsDir, { recursive: true });
        for (const [scriptName, content] of scripts) {
          if (!SCRIPT_FILENAME_RE.test(scriptName) || scriptName.includes('..')) {
            const err = new Error(`invalid script filename: ${scriptName}`);
            err.statusCode = 400;
            throw err;
          }
          writeFileSync(join(scriptsDir, scriptName), String(content ?? ''), 'utf8');
          installedScripts.push({
            name: scriptName,
            path: resolve(join(targetDir, 'scripts', scriptName)),
          });
        }
        installedScripts.sort((a, b) => a.name.localeCompare(b.name));
      }

      const installedMeta = {
        slug: cleanName,
        version: entry.version || '1.0.0',
        sha256: resolvedFiles.sha256 || '',
        trustTier: entry.trustTier || 'official',
        installedAt: new Date().toISOString(),
      };
      writeFileSync(join(stageDir, '.installed.json'), JSON.stringify(installedMeta, null, 2), 'utf8');

      const hadExisting = existsSync(targetDir);
      if (hadExisting) {
        renameSync(targetDir, backupDir);
      }
      try {
        renameSync(stageDir, targetDir);
        if (hadExisting) {
          rmSync(backupDir, { recursive: true, force: true });
        }
      } catch (swapErr) {
        if (hadExisting && existsSync(backupDir) && !existsSync(targetDir)) {
          renameSync(backupDir, targetDir);
        }
        throw swapErr;
      }
    } catch (err) {
      rmSync(stageDir, { recursive: true, force: true });
      throw err;
    }

    const fm = parseSkillFrontmatter(resolvedFiles.skillMd);
    const permissions = normalizePermissions(entry.permissions || fm.permissions);
    const auth = normalizeAuth(entry.auth || fm.auth);
    const antiBot = normalizeAntiBot(entry.antiBot || fm.antiBot);
    const lastVerifiedAt = String(entry.lastVerifiedAt || fm.lastVerifiedAt || '').trim();

    this.invalidate();
    this.#emitChange({ type: 'skill-installed', name: cleanName });

    return {
      name: cleanName,
      description: String(entry.description || '').trim(),
      domains: entry.domains,
      permissions,
      hasWritePermission: permissions.includes('write'),
      auth,
      antiBot,
      lastVerifiedAt,
      installedVersion: entry.version || '1.0.0',
      latestVersion: entry.version || '1.0.0',
      updateAvailable: false,
      trustTier: entry.trustTier || 'official',
      health: computeSkillHealth(this.healthMap[cleanName], {
        lastVerifiedAt,
        staleDays: this.staleDays,
      }),
      source: 'local',
      installed: true,
      path: resolve(join(targetDir, 'SKILL.md')),
      scripts: installedScripts,
    };
  }

  uninstallSkill(skillName) {
    const cleanName = String(skillName || '').trim();
    if (!SKILL_NAME_RE.test(cleanName)) {
      const err = new Error('invalid skill name');
      err.statusCode = 400;
      throw err;
    }
    if (!this.userSkillsDir) {
      const err = new Error('userSkillsDir is not configured');
      err.statusCode = 500;
      throw err;
    }
    const targetDir = join(this.userSkillsDir, cleanName);
    if (!existsSync(targetDir)) {
      const err = new Error(`installed skill not found: ${cleanName}`);
      err.statusCode = 404;
      throw err;
    }
    rmSync(targetDir, { recursive: true, force: true });
    this.invalidate();
    this.#emitChange({ type: 'skill-uninstalled', name: cleanName });
    return { name: cleanName, removed: true };
  }

  formatMatchedSkillsPrompt(url, options = {}) {
    const host = normalizeHost(url);
    if (!host) return '';
    const matches = this.matchUrl(url);
    if (matches.length === 0) return '';
    const spaceId = Number.isInteger(options?.spaceId) ? options.spaceId : null;

    const lines = [`<matched_site_skills domain="${host}">`];
    for (const s of matches) {
      const perms = Array.isArray(s.permissions) ? s.permissions.join(',') : 'read';
      const authMode = normalizeAuth(s.auth);
      const antiBotMode = normalizeAntiBot(s.antiBot);
      const healthStatus = s.health?.status || 'unknown';
      if (s.source === 'local') {
        const scriptList = Array.isArray(s.scripts) && s.scripts.length > 0
          ? `, scripts=[${s.scripts.map((sc) => JSON.stringify(sc.path)).join(', ')}]`
          : '';
        lines.push(
          `- skill "${s.name}" (local, permissions=[${perms}], auth=${authMode}, antiBot=${antiBotMode}, health=${healthStatus}, path=${JSON.stringify(s.path)}${scriptList}): ${s.description}`,
        );
      } else {
        lines.push(
          `- skill "${s.name}" (marketplace, permissions=[${perms}], auth=${authMode}, antiBot=${antiBotMode}, not yet installed): ${s.description}`,
        );
      }
    }
    const hasLocal = matches.some((m) => m.source === 'local');
    const hasScripts = matches.some((m) => m.source === 'local' && Array.isArray(m.scripts) && m.scripts.length > 0);
    const hasWrite = matches.some((m) => m.source === 'local' && m.hasWritePermission);
    const hasAuthRequired = matches.some((m) => m.source === 'local' && m.auth === 'required');
    const hasStrictAntiBot = matches.some((m) => m.source === 'local' && m.antiBot === 'strict');
    const needsHeal = matches.some((m) => m.source === 'local' && (m.health?.status === 'degraded' || m.health?.status === 'stale'));
    const hasMarket = matches.some((m) => m.source === 'marketplace');
    const guidance = [];
    if (spaceId !== null) {
      guidance.push(
        `In-place vs new-space choice: the user is ALREADY viewing this site in Space ${spaceId}. For pure read-only summary, run \`browseokay read\` silently without asking. For interactive actions/tests, if the user did not explicitly choose current page vs new space, call \`ask_user_question\` to let them pick "直接在当前页面操作 (Space ${spaceId})" vs "新开独立空间操作"; if current page is chosen, pass \`--arg spaceId=${spaceId}\` (if supported) or run \`const task = await claimTaskSpace(${spaceId}); const page = task.userPage();\` in ONE round, calling \`await task.handOff()\` in the SAME round if login/CAPTCHA appears.`,
      );
    }
    if (hasScripts) {
      guidance.push(
        'Fast path: run matching scripts via `browseokay nodejs --file "<path>" --arg key=value`; if a script fails due to site changes, fall back to SKILL.md / `page.snapshot()` and offer to update the skill.',
      );
    }
    if (hasLocal) {
      guidance.push(
        'Before automating or inspecting this website, read the matched local skill SKILL.md (load files under references/ only when that specific sub-flow is actually reached, e.g. do not pre-load post-login references before login succeeds) and execute in ONE round. `browseokay` is already on PATH — NEVER run `which browseokay`, `browseokay --help`, `browseokay skill`, or `ls` on the skill directory.',
      );
    }
    if (hasAuthRequired) {
      guidance.push(
        'Auth guardrail: one or more matched skills declare auth=required — check login state immediately in the same round and call `await task.handOff()` if signed out; never run blind unauthenticated searches.',
      );
    }
    if (hasStrictAntiBot) {
      guidance.push(
        'Anti-bot guardrail: one or more matched skills declare antiBot=strict — keep single-tab gentle pacing, use real UI interactions (never `page.fetch` signed endpoints), and never bypass CAPTCHAs or security checks.',
      );
    }
    if (hasWrite) {
      guidance.push(
        'Write guardrail: one or more matched skills declare write permissions — NEVER perform write actions (posting, commenting, submitting forms, modifying data, messaging) without explicit user confirmation.',
      );
    }
    if (needsHeal) {
      guidance.push(
        'Health warning: a matched skill is marked degraded or stale; verify selectors with `page.snapshot()` before trusting old selectors and offer to refresh the skill.',
      );
    }
    if (hasMarket) {
      guidance.push(
        'Mention available marketplace skills concisely; the user can install them in one click from the browser tab menu.',
      );
    }
    if (guidance.length > 0) {
      lines.push(`Guidance: ${guidance.join(' ')}`);
    }
    lines.push('</matched_site_skills>');
    return lines.join('\n');
  }
}
