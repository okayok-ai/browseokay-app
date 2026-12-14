#!/usr/bin/env node
import { createHash, createHmac } from 'node:crypto';
import { existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseSkillFrontmatter } from '../plugins/browser-context/site-skills.mjs';

const CATALOG_DIR = dirname(fileURLToPath(import.meta.url));
const ROSTER_PATH = join(CATALOG_DIR, 'roster.json');
const SKILLS_DIR = join(CATALOG_DIR, 'skills');

const SLUG_RE = /^[a-z0-9][a-z0-9-]{0,63}$/;
const SKILL_FILE_PATH_RE =
  /^(?:SKILL\.md|scripts\/[a-z0-9][a-z0-9._-]{0,63}\.mjs|references\/[a-z0-9][a-z0-9._-]{0,63}\.md)$/i;
const MAX_PACKAGE_BYTES = 512 * 1024;

const FORBIDDEN_DOMAIN_PATTERNS = [
  /^\*$/,
  /^\*?\./,
  /^localhost$/i,
  /^127\.0\.0\.1$/,
  /^::1$/,
  /^chrome:\/\//i,
  /^file:\/\//i,
];

const FORBIDDEN_SCRIPT_RULES = [
  { id: 'auth_token_env', re: /\bBROWSEOKAY_AUTH_TOKEN\b/, reason: 'must not reference BROWSEOKAY_AUTH_TOKEN' },
  { id: 'child_process', re: /\b(?:node:)?child_process\b/, reason: 'must not import child_process' },
  { id: 'fs_rm', re: /\brmSync\s*\(/, reason: 'must not call rmSync' },
  { id: 'fs_unlink', re: /\bunlinkSync\s*\(/, reason: 'must not call unlinkSync' },
  { id: 'fs_write', re: /\bwriteFileSync\s*\(/, reason: 'must not call writeFileSync' },
  { id: 'eval_call', re: /\beval\s*\(/, reason: 'must not call eval()' },
  { id: 'new_function', re: /\bnew\s+Function\s*\(/, reason: 'must not invoke new Function()' },
];

export function scanSkillSecurity({ slug, domains, files }) {
  const errors = [];
  if (!SLUG_RE.test(String(slug || ''))) {
    errors.push(`invalid slug "${slug}"`);
  }
  if (!Array.isArray(domains) || domains.length === 0) {
    errors.push('domains must be a non-empty array');
  } else {
    for (const d of domains) {
      const clean = String(d || '').trim();
      if (!clean || FORBIDDEN_DOMAIN_PATTERNS.some((re) => re.test(clean))) {
        errors.push(`forbidden domain pattern "${d}"`);
      }
    }
  }

  if (!files || typeof files !== 'object' || typeof files['SKILL.md'] !== 'string') {
    errors.push('missing SKILL.md');
  } else {
    let totalBytes = 0;
    for (const [relPath, content] of Object.entries(files)) {
      if (relPath.includes('..') || !SKILL_FILE_PATH_RE.test(relPath)) {
        errors.push(`disallowed file path "${relPath}"`);
        continue;
      }
      const text = String(content ?? '');
      totalBytes += Buffer.byteLength(relPath, 'utf8') + Buffer.byteLength(text, 'utf8');
      if (relPath.startsWith('scripts/')) {
        for (const rule of FORBIDDEN_SCRIPT_RULES) {
          if (rule.re.test(text)) {
            errors.push(`${relPath}: security violation (${rule.id}) — ${rule.reason}`);
          }
        }
      }
    }
    if (totalBytes > MAX_PACKAGE_BYTES) {
      errors.push(`package byte size ${totalBytes} exceeds limit ${MAX_PACKAGE_BYTES}`);
    }
  }

  return { ok: errors.length === 0, errors };
}

function readSkillFiles(dir) {
  const files = {};
  const skillMdPath = join(dir, 'SKILL.md');
  if (existsSync(skillMdPath)) {
    files['SKILL.md'] = readFileSync(skillMdPath, 'utf8');
  }
  for (const [sub, extRe] of [
    ['scripts', /\.(?:m?js)$/i],
    ['references', /\.md$/i],
  ]) {
    const subDir = join(dir, sub);
    if (!existsSync(subDir)) continue;
    for (const name of readdirSync(subDir).sort()) {
      if (!extRe.test(name)) continue;
      files[`${sub}/${name}`] = readFileSync(join(subDir, name), 'utf8');
    }
  }
  return files;
}

export function buildR2CatalogArtifacts({
  catalogDir = CATALOG_DIR,
  outDir = join(tmpdir(), 'browseokay-r2-skills-dist'),
  basePackageUrl = 'https://assets.atlas.okayok.ai/skills/browseokay/packages',
  version = '1.0.0',
} = {}) {
  const roster = JSON.parse(readFileSync(join(catalogDir, 'roster.json'), 'utf8'));
  const rosterMap = new Map((roster.primary || []).map((s) => [s.name, s]));
  const skillsDir = join(catalogDir, 'skills');

  const skillDirs = readdirSync(skillsDir, { withFileTypes: true })
    .filter((d) => d.isDirectory())
    .map((d) => d.name)
    .sort();

  const cleanBaseUrl = basePackageUrl.replace(/\/+$/, '');
  const securityErrors = [];
  const indexEntries = [];
  const packagesDir = join(outDir, 'packages');
  mkdirSync(packagesDir, { recursive: true });

  let withScripts = 0;

  for (const dirName of skillDirs) {
    const dir = join(skillsDir, dirName);
    const files = readSkillFiles(dir);
    if (!files['SKILL.md']) {
      securityErrors.push({ slug: dirName, errors: ['missing SKILL.md'] });
      continue;
    }

    const fm = parseSkillFrontmatter(files['SKILL.md']);
    const slug = fm.name || dirName;
    const domains = Array.isArray(fm.domains) ? fm.domains : [];
    const scan = scanSkillSecurity({ slug, domains, files });
    if (!scan.ok) {
      securityErrors.push({ slug, errors: scan.errors });
      continue;
    }

    const meta = rosterMap.get(slug) || {};
    const permissions =
      Array.isArray(fm.permissions) && fm.permissions.length > 0 ? fm.permissions : ['read'];
    const auth = fm.auth || 'none';
    const antiBot = fm.antiBot || 'none';
    const lastVerifiedAt = fm.lastVerifiedAt || '2026-12-14';
    const hasScripts = Object.keys(files).some((k) => k.startsWith('scripts/'));
    if (hasScripts) withScripts++;

    const pkgPayload = {
      schemaVersion: 1,
      slug,
      version,
      trustTier: 'official',
      domains,
      permissions,
      auth,
      antiBot,
      lastVerifiedAt,
      files,
    };
    const pkgBytes = Buffer.from(JSON.stringify(pkgPayload, null, 2) + '\n', 'utf8');
    const sha256 = createHash('sha256').update(pkgBytes).digest('hex');
    const packagePath = `${slug}/${version}.json`;

    const slugOutDir = join(packagesDir, slug);
    mkdirSync(slugOutDir, { recursive: true });
    writeFileSync(join(slugOutDir, `${version}.json`), pkgBytes);

    indexEntries.push({
      slug,
      name: meta.displayName || slug,
      description: fm.description || '',
      domains,
      industry: meta.industry || 'unknown',
      region: meta.region || 'unknown',
      permissions,
      auth,
      antiBot,
      trustTier: 'official',
      hasScripts,
      version,
      sha256,
      lastVerifiedAt,
      packagePath,
    });
  }

  if (securityErrors.length > 0) {
    return {
      ok: false,
      totalSkills: skillDirs.length,
      packed: indexEntries.length,
      withScripts,
      indexBytes: 0,
      securityErrors,
      outDir,
    };
  }

  const indexPayload = {
    schemaVersion: 1,
    generatedAt: new Date().toISOString(),
    basePackageUrl: cleanBaseUrl,
    skills: indexEntries,
  };
  const indexBytes = Buffer.from(JSON.stringify(indexPayload, null, 2) + '\n', 'utf8');
  writeFileSync(join(outDir, 'index.v1.json'), indexBytes);

  return {
    ok: true,
    totalSkills: indexEntries.length,
    withScripts,
    indexBytes: indexBytes.length,
    securityErrors: [],
    outDir,
  };
}

function hmac(key, msg) {
  return createHmac('sha256', key).update(msg, 'utf8').digest();
}

function sha256Hex(buf) {
  return createHash('sha256').update(buf).digest('hex');
}

async function r2PutObject({
  accountId,
  accessKeyId,
  secretAccessKey,
  sessionToken = '',
  bucket,
  key,
  body,
  cacheControl,
}) {
  const endpoint = `https://${accountId}.r2.cloudflarestorage.com`;
  const host = `${accountId}.r2.cloudflarestorage.com`;
  const encodedKey = key.split('/').map(encodeURIComponent).join('/');
  const canonicalUri = `/${bucket}/${encodedKey}`;
  const now = new Date();
  const amzDate = now.toISOString().replace(/[:-]|\.\d{3}/g, '');
  const dateStamp = amzDate.slice(0, 8);
  const payloadHash = sha256Hex(body);
  const canonicalHeaders =
    `cache-control:${cacheControl}\n` +
    `content-type:application/json; charset=utf-8\n` +
    `host:${host}\n` +
    `x-amz-content-sha256:${payloadHash}\n` +
    `x-amz-date:${amzDate}\n` +
    (sessionToken ? `x-amz-security-token:${sessionToken}\n` : '');
  const signedHeaders = sessionToken
    ? 'cache-control;content-type;host;x-amz-content-sha256;x-amz-date;x-amz-security-token'
    : 'cache-control;content-type;host;x-amz-content-sha256;x-amz-date';
  const canonicalRequest = [
    'PUT',
    canonicalUri,
    '',
    canonicalHeaders,
    signedHeaders,
    payloadHash,
  ].join('\n');
  const credentialScope = `${dateStamp}/auto/s3/aws4_request`;
  const stringToSign = [
    'AWS4-HMAC-SHA256',
    amzDate,
    credentialScope,
    sha256Hex(Buffer.from(canonicalRequest, 'utf8')),
  ].join('\n');
  const kDate = hmac(`AWS4${secretAccessKey}`, dateStamp);
  const kRegion = hmac(kDate, 'auto');
  const kService = hmac(kRegion, 's3');
  const kSigning = hmac(kService, 'aws4_request');
  const signature = createHmac('sha256', kSigning).update(stringToSign, 'utf8').digest('hex');
  const authorization =
    `AWS4-HMAC-SHA256 Credential=${accessKeyId}/${credentialScope}, ` +
    `SignedHeaders=${signedHeaders}, Signature=${signature}`;

  const reqHeaders = {
    'Cache-Control': cacheControl,
    'Content-Type': 'application/json; charset=utf-8',
    'x-amz-content-sha256': payloadHash,
    'x-amz-date': amzDate,
    Authorization: authorization,
  };
  if (sessionToken) {
    reqHeaders['x-amz-security-token'] = sessionToken;
  }

  const res = await fetch(`${endpoint}${canonicalUri}`, {
    method: 'PUT',
    headers: reqHeaders,
    body,
  });
  if (!res.ok) {
    const text = await res.text().catch(() => '');
    throw new Error(`R2 PUT ${key} failed (${res.status}): ${text.slice(0, 200)}`);
  }
}

async function uploadArtifactsToR2(outDir) {
  const accountId = (process.env.R2_ACCOUNT_ID || '').trim();
  const accessKeyId = (process.env.R2_ACCESS_KEY_ID || '').trim();
  const secretAccessKey = (process.env.R2_SECRET_ACCESS_KEY || '').trim();
  const sessionToken = (process.env.R2_SESSION_TOKEN || '').trim();
  const bucket = (process.env.R2_BUCKET || '').trim();
  const prefix = (process.env.R2_UPLOAD_PREFIX || 'skills/browseokay')
    .trim()
    .replace(/^\/+|\/+$/g, '');
  if (!accountId || !accessKeyId || !secretAccessKey || !bucket) {
    throw new Error(
      'R2_ACCOUNT_ID, R2_ACCESS_KEY_ID, R2_SECRET_ACCESS_KEY, and R2_BUCKET are required for --upload',
    );
  }

  const indexData = JSON.parse(readFileSync(join(outDir, 'index.v1.json'), 'utf8'));
  for (const s of indexData.skills) {
    const pkgBytes = readFileSync(join(outDir, 'packages', s.packagePath));
    await r2PutObject({
      accountId,
      accessKeyId,
      secretAccessKey,
      sessionToken,
      bucket,
      key: `${prefix}/packages/${s.packagePath}`,
      body: pkgBytes,
      cacheControl: 'public, max-age=31536000, immutable',
    });
  }
  await r2PutObject({
    accountId,
    accessKeyId,
    secretAccessKey,
    sessionToken,
    bucket,
    key: `${prefix}/index.v1.json`,
    body: readFileSync(join(outDir, 'index.v1.json')),
    cacheControl: 'public, max-age=300, stale-while-revalidate=86400',
  });
  return { uploadedPackages: indexData.skills.length, indexKey: `${prefix}/index.v1.json` };
}

function parseCliArgs(argv) {
  const out = {
    outDir: join(tmpdir(), 'browseokay-r2-skills-dist'),
    basePackageUrl:
      process.env.BROWSEOKAY_R2_BASE_URL ||
      'https://assets.atlas.okayok.ai/skills/browseokay/packages',
    version: '1.0.0',
    upload: false,
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--out' && argv[i + 1]) out.outDir = resolve(argv[++i]);
    else if (a === '--base-url' && argv[i + 1]) out.basePackageUrl = argv[++i];
    else if (a === '--version' && argv[i + 1]) out.version = argv[++i];
    else if (a === '--upload') out.upload = true;
  }
  return out;
}

const isEntrypoint =
  process.argv[1] && resolve(fileURLToPath(import.meta.url)) === resolve(process.argv[1]);

if (isEntrypoint) {
  const opts = parseCliArgs(process.argv.slice(2));
  const summary = buildR2CatalogArtifacts(opts);
  if (!summary.ok) {
    console.error(JSON.stringify(summary, null, 2));
    process.exit(1);
  }
  if (opts.upload) {
    const uploadResult = await uploadArtifactsToR2(summary.outDir);
    console.log(JSON.stringify({ ...summary, upload: uploadResult }, null, 2));
  } else {
    console.log(JSON.stringify(summary, null, 2));
  }
}
