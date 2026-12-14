#!/usr/bin/env node
import { existsSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseSkillFrontmatter } from '../plugins/browser-context/site-skills.mjs';

const CATALOG_DIR = dirname(fileURLToPath(import.meta.url));
const ROSTER_PATH = join(CATALOG_DIR, 'roster.json');
const SKILLS_DIR = join(CATALOG_DIR, 'skills');
const MANIFEST_PATH = join(CATALOG_DIR, 'manifest.json');
const MARKETPLACE_SEED_PATH = resolve(CATALOG_DIR, '../plugins/browser-context/marketplace-seed.json');
const PROBES_DIR = process.env.SITE_PROBES_DIR || join(CATALOG_DIR, '.probes');

function readTextFiles(dirPath, filterFn) {
  if (!existsSync(dirPath)) return undefined;
  const out = {};
  for (const name of readdirSync(dirPath).sort()) {
    if (!filterFn(name)) continue;
    out[name] = readFileSync(join(dirPath, name), 'utf8');
  }
  return Object.keys(out).length > 0 ? out : undefined;
}

function main() {
  const roster = JSON.parse(readFileSync(ROSTER_PATH, 'utf8'));
  const rosterMap = new Map(roster.primary.map((s) => [s.name, s]));

  const skillDirs = readdirSync(SKILLS_DIR, { withFileTypes: true })
    .filter((d) => d.isDirectory())
    .map((d) => d.name)
    .sort();

  const skills = [];
  const manifestEntries = [];

  for (const dirName of skillDirs) {
    const dir = join(SKILLS_DIR, dirName);
    const skillMdPath = join(dir, 'SKILL.md');
    if (!existsSync(skillMdPath)) {
      throw new Error(`Missing SKILL.md in ${dir}`);
    }
    const skillMd = readFileSync(skillMdPath, 'utf8');
    const fm = parseSkillFrontmatter(skillMd);
    const name = fm.name || dirName;
    if (!/^[a-z0-9][a-z0-9-]{0,63}$/.test(name)) {
      throw new Error(`Invalid skill name: ${name}`);
    }
    if (!Array.isArray(fm.domains) || fm.domains.length === 0) {
      throw new Error(`Missing domains for ${name}`);
    }

    const references = readTextFiles(join(dir, 'references'), (f) => /\.md$/i.test(f));
    const scripts = readTextFiles(join(dir, 'scripts'), (f) => /\.(m?js)$/i.test(f));

    const entry = {
      name,
      description: fm.description || '',
      domains: fm.domains,
      permissions: fm.permissions && fm.permissions.length ? fm.permissions : ['read'],
      auth: fm.auth || 'none',
      antiBot: fm.antiBot || 'none',
      lastVerifiedAt: fm.lastVerifiedAt || '2026-12-14',
      whenToUse: fm.whenToUse || '',
      skillMd,
      ...(references ? { references } : {}),
      ...(scripts ? { scripts } : {}),
    };
    skills.push(entry);

    const meta = rosterMap.get(name) || {};
    const probePath = join(PROBES_DIR, `${name}.json`);
    const probe = existsSync(probePath) ? JSON.parse(readFileSync(probePath, 'utf8')) : {};

    manifestEntries.push({
      name,
      displayName: meta.displayName || name,
      region: meta.region || 'unknown',
      industry: meta.industry || 'unknown',
      entryUrl: meta.entryUrl || '',
      finalUrl: probe.finalUrl || meta.entryUrl || '',
      domains: entry.domains,
      permissions: entry.permissions,
      auth: entry.auth,
      antiBot: entry.antiBot,
      lastVerifiedAt: entry.lastVerifiedAt,
      gateType: probe.gateType || 'unknown',
      reachable: Boolean(probe.reachable),
      hasScript: Boolean(scripts && Object.keys(scripts).length > 0),
      scriptFiles: scripts ? Object.keys(scripts) : [],
      referenceFiles: references ? Object.keys(references) : [],
    });
  }

  const generatedAt = new Date().toISOString();
  writeFileSync(
    MARKETPLACE_SEED_PATH,
    JSON.stringify({ version: 1, generatedAt, count: skills.length, skills }, null, 2) + '\n',
    'utf8',
  );
  writeFileSync(
    MANIFEST_PATH,
    JSON.stringify({ version: 1, generatedAt, count: manifestEntries.length, swaps: roster.swaps || [], entries: manifestEntries }, null, 2) + '\n',
    'utf8',
  );

  console.log(
    JSON.stringify(
      {
        compiled: skills.length,
        withScripts: manifestEntries.filter((x) => x.hasScript).length,
        marketplaceSeedPath: MARKETPLACE_SEED_PATH,
        manifestPath: MANIFEST_PATH,
      },
      null,
      2,
    ),
  );
}

main();
