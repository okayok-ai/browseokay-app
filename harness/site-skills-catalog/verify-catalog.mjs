#!/usr/bin/env node
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseSkillFrontmatter, SiteSkillRegistry } from '../plugins/browser-context/site-skills.mjs';

const CATALOG_DIR = dirname(fileURLToPath(import.meta.url));
const SKILLS_DIR = join(CATALOG_DIR, 'skills');
const MANIFEST_PATH = join(CATALOG_DIR, 'manifest.json');
const MARKETPLACE_SEED_PATH = resolve(CATALOG_DIR, '../plugins/browser-context/marketplace-seed.json');
const VERIFY_OUT_PATH = process.env.SITE_VERIFY_OUT || join(tmpdir(), 'browseokay-script-verify-results.json');

const CLI_BIN =
  process.env.BROWSEOKAY_CLI_BIN ||
  join(homedir(), 'Library/Application Support/Browseokay-Dev/Default/browseokay_harness_data/bin/browseokay');
const SOCK_PATH =
  process.env.BROWSEOKAY_AGENT_SOCK ||
  join(homedir(), 'Library/Application Support/Browseokay-Dev/agent.sock');
const SDK_PATH =
  process.env.BROWSEOKAY_SDK_PATH ||
  resolve(CATALOG_DIR, '../../../browseokay-agent/package/ego-browser/dist/out/index.js');

function runLayer1() {
  const manifest = JSON.parse(readFileSync(MANIFEST_PATH, 'utf8'));
  const seed = JSON.parse(readFileSync(MARKETPLACE_SEED_PATH, 'utf8'));
  const errors = [];

  if (seed.skills.length < 100) {
    errors.push(`Expected >= 100 skills, got ${seed.skills.length}`);
  }
  if (seed.skills.length !== manifest.entries.length) {
    errors.push(`Seed count (${seed.skills.length}) != manifest count (${manifest.entries.length})`);
  }

  const seenNames = new Set();
  const byRegion = { cn: 0, global: 0, other: 0 };
  const industries = new Set();
  let scriptFilesChecked = 0;

  for (const entry of manifest.entries) {
    if (seenNames.has(entry.name)) {
      errors.push(`Duplicate skill name: ${entry.name}`);
    }
    seenNames.add(entry.name);
    if (!/^[a-z0-9][a-z0-9-]{0,63}$/.test(entry.name)) {
      errors.push(`Invalid skill name: ${entry.name}`);
    }
    byRegion[entry.region === 'cn' || entry.region === 'global' ? entry.region : 'other']++;
    industries.add(entry.industry);

    const skillDir = join(SKILLS_DIR, entry.name);
    const skillMdPath = join(skillDir, 'SKILL.md');
    if (!existsSync(skillMdPath)) {
      errors.push(`Missing SKILL.md for ${entry.name}`);
      continue;
    }
    const md = readFileSync(skillMdPath, 'utf8');
    const lineCount = md.split('\n').length;
    if (lineCount > 150) {
      errors.push(`${entry.name}/SKILL.md exceeds 150 lines (${lineCount})`);
    }
    const fm = parseSkillFrontmatter(md);
    if (fm.name !== entry.name) {
      errors.push(`${entry.name}/SKILL.md frontmatter name mismatch: ${fm.name}`);
    }
    if (!Array.isArray(fm.domains) || fm.domains.length === 0) {
      errors.push(`${entry.name}/SKILL.md missing domains`);
    }
    if (!['none', 'optional', 'required'].includes(String(fm.auth || ''))) {
      errors.push(`${entry.name}/SKILL.md invalid auth: ${fm.auth}`);
    }
    if (!['none', 'strict'].includes(String(fm.antiBot || ''))) {
      errors.push(`${entry.name}/SKILL.md invalid antiBot: ${fm.antiBot}`);
    }

    const scriptsDir = join(skillDir, 'scripts');
    if (existsSync(scriptsDir)) {
      for (const f of readdirSync(scriptsDir)) {
        if (!/\.(m?js)$/i.test(f)) continue;
        const p = join(scriptsDir, f);
        try {
          execFileSync(process.execPath, ['--check', p], { stdio: 'pipe' });
          scriptFilesChecked++;
        } catch (err) {
          errors.push(`Syntax error in ${p}: ${err.stderr?.toString() || err.message}`);
        }
      }
    }
  }

  return {
    layer: 1,
    ok: errors.length === 0,
    totalSkills: seed.skills.length,
    byRegion,
    industryCount: industries.size,
    scriptFilesChecked,
    errors,
  };
}

async function runLayer2() {
  const manifest = JSON.parse(readFileSync(MANIFEST_PATH, 'utf8'));
  const root = mkdtempSync(join(tmpdir(), 'bok-verify-l2-'));
  const userSkillsDir = join(root, 'skills');
  mkdirSync(userSkillsDir, { recursive: true });
  const registry = new SiteSkillRegistry({
    userSkillsDir,
    marketplaceSeedPath: MARKETPLACE_SEED_PATH,
    healthFilePath: join(root, 'health.json'),
  });

  const matchFailures = [];
  const installFailures = [];

  try {
    for (const entry of manifest.entries) {
      const testUrls = [entry.entryUrl, entry.finalUrl].filter((u) => typeof u === 'string' && u.startsWith('http'));
      let matched = false;
      for (const u of testUrls) {
        const res = registry.matchUrl(u);
        if (res.some((m) => m.name === entry.name)) {
          matched = true;
          break;
        }
      }
      if (!matched) {
        matchFailures.push({ name: entry.name, domains: entry.domains, testUrls });
      }
      try {
        const installed = await registry.installMarketplaceSkill(entry.name);
        if (!installed?.path || !existsSync(installed.path)) {
          installFailures.push({ name: entry.name, error: 'SKILL.md missing after install' });
        } else if (entry.hasScript) {
          const okScripts =
            Array.isArray(installed.scripts) &&
            installed.scripts.length > 0 &&
            installed.scripts.every((sc) => existsSync(sc.path));
          if (!okScripts) {
            installFailures.push({ name: entry.name, error: 'script file missing after install' });
          }
        }
      } catch (err) {
        installFailures.push({ name: entry.name, error: String(err?.message || err) });
      }
    }
  } finally {
    rmSync(root, { recursive: true, force: true });
  }

  return {
    layer: 2,
    ok: matchFailures.length === 0 && installFailures.length === 0,
    tested: manifest.entries.length,
    matchFailures,
    installFailures,
  };
}

function runLayer3(offset = 0, limit = 1000, onlySet = null) {
  const manifest = JSON.parse(readFileSync(MANIFEST_PATH, 'utf8'));
  const scriptTargets = manifest.entries.filter((e) => e.hasScript && e.scriptFiles.length > 0);
  const validScriptNames = new Set(scriptTargets.map((e) => e.name));
  const slice = onlySet
    ? scriptTargets.filter((e) => onlySet.has(e.name))
    : scriptTargets.slice(offset, offset + limit);

  let prevResults = {};
  if (existsSync(VERIFY_OUT_PATH)) {
    try {
      const raw = JSON.parse(readFileSync(VERIFY_OUT_PATH, 'utf8')).bySite || {};
      for (const [k, v] of Object.entries(raw)) {
        if (validScriptNames.has(k)) prevResults[k] = v;
      }
    } catch {
      prevResults = {};
    }
  }

  const batchSummary = [];
  for (const entry of slice) {
    const scriptName = entry.scriptFiles[0];
    const absPath = join(SKILLS_DIR, entry.name, 'scripts', scriptName);
    const t0 = Date.now();
    let result = {
      name: entry.name,
      script: scriptName,
      ok: false,
      gated: false,
      count: 0,
      elapsedMs: 0,
      error: null,
      sampleTitle: '',
    };
    try {
      const stdout = execFileSync(CLI_BIN, ['nodejs', '--file', absPath, '--arg', 'limit=5'], {
        env: {
          ...process.env,
          BROWSEOKAY_AGENT_SOCK: SOCK_PATH,
          BROWSEOKAY_SDK_PATH: SDK_PATH,
        },
        encoding: 'utf8',
        timeout: 35000,
      });
      // Parse JSON block (object or array) before trailing [space ...] status line
      const cleaned = stdout.replace(/\n\[[^\n]+\]\s*$/, '').trim();
      const firstObj = cleaned.indexOf('{');
      const firstArr = cleaned.indexOf('[');
      const startIdx =
        firstObj !== -1 && (firstArr === -1 || firstObj < firstArr) ? firstObj : firstArr;
      const endIdx =
        startIdx === firstObj ? cleaned.lastIndexOf('}') : cleaned.lastIndexOf(']');
      if (startIdx === -1 || endIdx === -1 || endIdx <= startIdx) {
        throw new Error(`No JSON payload in stdout: ${cleaned.slice(0, 140)}`);
      }
      const parsed = JSON.parse(cleaned.slice(startIdx, endIdx + 1));
      const rows = Array.isArray(parsed)
        ? parsed
        : Array.isArray(parsed.items)
          ? parsed.items
          : Array.isArray(parsed.repos)
            ? parsed.repos
            : Array.isArray(parsed.stories)
              ? parsed.stories
              : [];
      result.gated = Boolean(parsed.gated);
      result.handedOff = Boolean(parsed.handedOff);
      result.count = rows.length;
      result.sampleTitle = String(rows[0]?.title || rows[0]?.name || '').slice(0, 80);
      if (entry.auth === 'required' && result.gated && result.handedOff) {
        result.ok = true;
        result.sampleTitle = parsed.title || 'auth-gated handOff verified';
      } else {
        result.ok = !result.gated && rows.length >= 3;
      }
      if (!result.ok && !result.error) {
        result.error = result.gated ? `runtime gate: ${parsed.gateType}` : `only ${rows.length} items returned`;
      }
    } catch (err) {
      result.error = String(err?.stderr || err?.message || err).slice(0, 240);
    }
    result.elapsedMs = Date.now() - t0;
    prevResults[entry.name] = result;
    batchSummary.push(result);
    writeFileSync(
      VERIFY_OUT_PATH,
      JSON.stringify({ updatedAt: new Date().toISOString(), bySite: prevResults }, null, 2),
      'utf8',
    );
  }

  const allValues = Object.values(prevResults);
  const failed = allValues.filter((r) => !r.ok);
  return {
    layer: 3,
    testedThisRun: slice.length,
    totalScriptsInManifest: scriptTargets.length,
    totalRecorded: allValues.length,
    passed: allValues.filter((r) => r.ok).length,
    failedCount: failed.length,
    failed: failed.map((f) => ({ name: f.name, error: f.error, count: f.count })),
    batchSummary,
  };
}

const args = process.argv.slice(2);
const wantL1 = args.includes('--layer1') || args.includes('--all-static');
const wantL2 = args.includes('--layer2') || args.includes('--all-static');
const wantL3 = args.includes('--layer3');
const offsetIdx = args.indexOf('--offset');
const limitIdx = args.indexOf('--limit');
const onlyIdx = args.indexOf('--only');
const offset = offsetIdx !== -1 ? Number(args[offsetIdx + 1]) : 0;
const limit = limitIdx !== -1 ? Number(args[limitIdx + 1]) : 1000;
const onlySet = onlyIdx !== -1
  ? new Set(args[onlyIdx + 1].split(',').map((s) => s.trim()).filter(Boolean))
  : null;

if (!wantL1 && !wantL2 && !wantL3) {
  console.error('Usage: verify-catalog.mjs --all-static | --layer1 | --layer2 | --layer3 [--offset N --limit M | --only a,b]');
  process.exit(2);
}

const report = {};
let ok = true;
if (wantL1) {
  report.layer1 = runLayer1();
  if (!report.layer1.ok) ok = false;
}
if (wantL2) {
  report.layer2 = await runLayer2();
  if (!report.layer2.ok) ok = false;
}
if (wantL3) {
  report.layer3 = runLayer3(offset, limit, onlySet);
  if (report.layer3.failedCount > 0) ok = false;
}

console.log(JSON.stringify(report, null, 2));
if (!ok) process.exit(1);
