import { existsSync, mkdirSync, readdirSync, readFileSync, watch, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const SKILL_NAME_RE = /^[a-z0-9][a-z0-9-]{0,63}$/;
const REF_FILENAME_RE = /^[a-z0-9][a-z0-9._-]{0,63}\.md$/i;
const SCRIPT_FILENAME_RE = /^[a-z0-9][a-z0-9._-]{0,63}\.(?:m?js)$/i;
const DEFAULT_SCAN_TTL_MS = 1500;
const MARKETPLACE_FETCH_TIMEOUT_MS = 5000;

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

    if (key === 'domains') {
      const inline = parseInlineArray(val);
      if (inline !== null) {
        result.domains = inline;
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
        result.domains = list;
        continue;
      }
      result.domains = [stripQuotes(val)].filter(Boolean);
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

    entries.push({
      name: (fm.name || item.name).trim(),
      description: String(fm.description || '').trim(),
      whenToUse: String(fm.whenToUse || '').trim(),
      domains,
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
    this.marketplaceFile = options.marketplaceFile ? resolve(options.marketplaceFile) : '';
    this.scanTtlMs =
      Number.isFinite(options.scanTtlMs) && options.scanTtlMs > 0
        ? options.scanTtlMs
        : DEFAULT_SCAN_TTL_MS;
    this.logger = options.logger;

    this.cachedLocal = null;
    this.cachedAt = 0;
    this.marketplaceCatalog = [];
    this.listeners = new Set();
    this.watcher = null;
    this.disposed = false;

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

  #readCatalogFile(filePath) {
    if (!filePath || !existsSync(filePath)) return null;
    try {
      const parsed = JSON.parse(readFileSync(filePath, 'utf8'));
      const skills = Array.isArray(parsed) ? parsed : parsed?.skills;
      if (!Array.isArray(skills)) return null;
      return skills.filter(
        (s) =>
          s &&
          typeof s === 'object' &&
          typeof s.name === 'string' &&
          SKILL_NAME_RE.test(s.name) &&
          Array.isArray(s.domains) &&
          s.domains.length > 0 &&
          typeof s.skillMd === 'string',
      );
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
      const list = this.#readCatalogFile(candidate);
      if (list) {
        this.marketplaceCatalog = list;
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
      const res = await fetch(this.marketplaceUrl, { signal: ctrl.signal });
      if (!res.ok) return false;
      const parsed = await res.json();
      const skills = Array.isArray(parsed) ? parsed : parsed?.skills;
      if (!Array.isArray(skills)) return false;
      const valid = skills.filter(
        (s) =>
          s &&
          typeof s === 'object' &&
          typeof s.name === 'string' &&
          SKILL_NAME_RE.test(s.name) &&
          Array.isArray(s.domains) &&
          s.domains.length > 0 &&
          typeof s.skillMd === 'string',
      );
      this.marketplaceCatalog = valid;
      if (this.marketplaceCachePath) {
        try {
          writeFileSync(
            this.marketplaceCachePath,
            JSON.stringify({ version: 1, skills: valid }, null, 2),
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

  matchUrl(url) {
    const host = normalizeHost(url);
    if (!host) return [];

    const matched = [];
    const seenNames = new Set();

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
      matched.push({
        name: skill.name,
        description: skill.description,
        domains: skill.domains,
        source: 'local',
        installed: true,
        path: skill.path,
        scripts: skill.scripts || [],
        score,
      });
    }

    for (const skill of this.marketplaceCatalog) {
      if (seenNames.has(skill.name)) continue;
      const score = bestScore(skill.domains);
      if (score <= 0) continue;
      seenNames.add(skill.name);
      matched.push({
        name: skill.name,
        description: String(skill.description || '').trim(),
        domains: skill.domains,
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

  installMarketplaceSkill(skillName) {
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

    const targetDir = join(this.userSkillsDir, cleanName);
    mkdirSync(targetDir, { recursive: true });
    const skillMdPath = join(targetDir, 'SKILL.md');
    writeFileSync(skillMdPath, entry.skillMd, 'utf8');

    if (entry.references && typeof entry.references === 'object') {
      const refs = Object.entries(entry.references);
      if (refs.length > 0) {
        const refsDir = join(targetDir, 'references');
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
    }

    const installedScripts = [];
    if (entry.scripts && typeof entry.scripts === 'object') {
      const scripts = Object.entries(entry.scripts);
      if (scripts.length > 0) {
        const scriptsDir = join(targetDir, 'scripts');
        mkdirSync(scriptsDir, { recursive: true });
        for (const [scriptName, content] of scripts) {
          if (!SCRIPT_FILENAME_RE.test(scriptName) || scriptName.includes('..')) {
            const err = new Error(`invalid script filename: ${scriptName}`);
            err.statusCode = 400;
            throw err;
          }
          const scriptPath = join(scriptsDir, scriptName);
          writeFileSync(scriptPath, String(content ?? ''), 'utf8');
          installedScripts.push({ name: scriptName, path: resolve(scriptPath) });
        }
        installedScripts.sort((a, b) => a.name.localeCompare(b.name));
      }
    }

    this.invalidate();
    this.#emitChange({ type: 'skill-installed', name: cleanName });

    return {
      name: cleanName,
      description: String(entry.description || '').trim(),
      domains: entry.domains,
      source: 'local',
      installed: true,
      path: resolve(skillMdPath),
      scripts: installedScripts,
    };
  }

  formatMatchedSkillsPrompt(url) {
    const host = normalizeHost(url);
    if (!host) return '';
    const matches = this.matchUrl(url);
    if (matches.length === 0) return '';

    const lines = [`<matched_site_skills domain="${host}">`];
    for (const s of matches) {
      if (s.source === 'local') {
        const scriptList = Array.isArray(s.scripts) && s.scripts.length > 0
          ? `, scripts=[${s.scripts.map((sc) => JSON.stringify(sc.path)).join(', ')}]`
          : '';
        lines.push(
          `- skill "${s.name}" (local, path=${JSON.stringify(s.path)}${scriptList}): ${s.description}`,
        );
      } else {
        lines.push(
          `- skill "${s.name}" (marketplace, not yet installed): ${s.description}`,
        );
      }
    }
    const hasLocal = matches.some((m) => m.source === 'local');
    const hasScripts = matches.some((m) => m.source === 'local' && Array.isArray(m.scripts) && m.scripts.length > 0);
    const hasMarket = matches.some((m) => m.source === 'marketplace');
    const guidance = [];
    if (hasScripts) {
      guidance.push(
        'Fast path: run matching scripts via `browseokay nodejs --file "<path>" --arg key=value`; if a script fails due to site changes, fall back to SKILL.md / `page.snapshot()` and offer to update the skill.',
      );
    }
    if (hasLocal) {
      guidance.push(
        'Before automating or inspecting this website, read the matched local skill SKILL.md (and only needed files under its references/ directory) and follow its verified selectors and safety rules. If it already includes a runnable browseokay nodejs recipe, run it directly instead of re-reading browseokay skill or hand-rolling raw beginUserRecording/sendCDPMessage.',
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
