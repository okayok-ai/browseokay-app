import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import {
  SiteSkillRegistry,
  computeSkillHealth,
  matchDomainPattern,
  normalizeHost,
  parseSkillFrontmatter,
} from '../plugins/browser-context/site-skills.mjs';

test('parseSkillFrontmatter extracts name, description, and domains in multiple formats', () => {
  const inline = parseSkillFrontmatter(`---
name: github
description: "Operate GitHub cleanly"
domains: ["github.com", "gist.github.com"]
permissions: ["read", "write"]
lastVerifiedAt: "2026-12-14"
---
# GitHub`);
  assert.equal(inline.name, 'github');
  assert.equal(inline.description, 'Operate GitHub cleanly');
  assert.deepEqual(inline.domains, ['github.com', 'gist.github.com']);
  assert.deepEqual(inline.permissions, ['read', 'write']);
  assert.equal(inline.lastVerifiedAt, '2026-12-14');

  const multiline = parseSkillFrontmatter(`---
name: zhipin
description: Search jobs
domains:
  - www.zhipin.com
  - zhipin.com
---
# Zhipin`);
  assert.deepEqual(multiline.domains, ['www.zhipin.com', 'zhipin.com']);
  assert.deepEqual(parseSkillFrontmatter('# No frontmatter'), {});
});

test('normalizeHost and matchDomainPattern handle exact, www, wildcard, and reject lookalikes', () => {
  assert.equal(normalizeHost('https://WWW.GitHub.com:443/orgs/deepseek-ai'), 'www.github.com');
  assert.equal(normalizeHost('chrome://settings/'), '');

  assert.equal(matchDomainPattern('https://github.com/trending', 'github.com'), 100);
  assert.equal(matchDomainPattern('https://www.zhipin.com/', 'zhipin.com'), 90);
  assert.equal(matchDomainPattern('https://docs.github.com/en', '*.github.com'), 80);
  assert.equal(matchDomainPattern('https://gist.github.com/', 'github.com'), 80);

  assert.equal(matchDomainPattern('https://evilgithub.com/', 'github.com'), 0);
  assert.equal(matchDomainPattern('https://evilgithub.com/', '*.github.com'), 0);
  assert.equal(matchDomainPattern('chrome://browseokay-spaces/', 'browseokay-spaces'), 0);
});

test('SiteSkillRegistry prioritizes local over marketplace and installs marketplace skills safely', () => {
  const root = mkdtempSync(join(tmpdir(), 'bok-site-skills-'));
  const userSkillsDir = join(root, 'user-skills');
  const seedPath = join(root, 'seed.json');
  mkdirSync(join(userSkillsDir, 'github'), { recursive: true });
  writeFileSync(
    join(userSkillsDir, 'github', 'SKILL.md'),
    `---\nname: github\ndescription: Local GitHub Skill\ndomains: ["github.com"]\npermissions: ["read", "write"]\nlastVerifiedAt: "2026-12-14"\n---\n# Local GitHub\n`,
    'utf8',
  );
  mkdirSync(join(userSkillsDir, 'github', 'scripts'), { recursive: true });
  writeFileSync(
    join(userSkillsDir, 'github', 'scripts', 'trending.mjs'),
    'console.log("trending");\n',
    'utf8',
  );
  writeFileSync(
    seedPath,
    JSON.stringify({
      version: 1,
      skills: [
        {
          name: 'github',
          description: 'Remote GitHub Marketplace Skill',
          domains: ['github.com'],
          skillMd: '---\nname: github\ndomains: ["github.com"]\n---\n# Marketplace',
        },
        {
          name: 'hackernews',
          description: 'HN Reader Skill',
          domains: ['news.ycombinator.com'],
          skillMd: '---\nname: hackernews\ndescription: HN Reader Skill\ndomains: ["news.ycombinator.com"]\n---\n# HN\n',
          references: {
            'stories.md': '# Stories\n',
          },
          scripts: {
            'frontpage.mjs': 'console.log("hn");\n',
          },
        },
      ],
    }),
    'utf8',
  );

  const registry = new SiteSkillRegistry({
    userSkillsDir,
    marketplaceSeedPath: seedPath,
  });

  try {
    const ghMatches = registry.matchUrl('https://github.com/deepseek-ai/DeepSeek-V3');
    assert.equal(ghMatches.length, 1);
    assert.equal(ghMatches[0].source, 'local');
    assert.equal(ghMatches[0].installed, true);
    assert.equal(ghMatches[0].description, 'Local GitHub Skill');
    assert.equal(ghMatches[0].scripts.length, 1);
    assert.equal(ghMatches[0].scripts[0].name, 'trending.mjs');

    const promptGh = registry.formatMatchedSkillsPrompt('https://github.com/trending');
    assert.match(promptGh, /<matched_site_skills domain="github\.com">/);
    assert.match(promptGh, /skill "github" \(local,/);
    assert.match(promptGh, /trending\.mjs/);
    assert.match(promptGh, /Fast path:/);

    const hnBefore = registry.matchUrl('https://news.ycombinator.com/news');
    assert.equal(hnBefore.length, 1);
    assert.equal(hnBefore[0].source, 'marketplace');
    assert.equal(hnBefore[0].installed, false);

    assert.throws(() => registry.installMarketplaceSkill('../escape'), /invalid skill name/);
    assert.throws(() => registry.installMarketplaceSkill('unknown-skill'), /not found/);

    const installed = registry.installMarketplaceSkill('hackernews');
    assert.equal(installed.source, 'local');
    assert.equal(installed.installed, true);
    assert.equal(installed.scripts.length, 1);
    assert.equal(installed.scripts[0].name, 'frontpage.mjs');
    assert.ok(existsSync(join(userSkillsDir, 'hackernews', 'SKILL.md')));
    assert.equal(
      readFileSync(join(userSkillsDir, 'hackernews', 'references', 'stories.md'), 'utf8'),
      '# Stories\n',
    );
    assert.equal(
      readFileSync(join(userSkillsDir, 'hackernews', 'scripts', 'frontpage.mjs'), 'utf8'),
      'console.log("hn");\n',
    );

    const hnAfter = registry.matchUrl('https://news.ycombinator.com/');
    assert.equal(hnAfter.length, 1);
    assert.equal(hnAfter[0].source, 'local');
    assert.equal(hnAfter[0].installed, true);

    assert.equal(ghMatches[0].hasWritePermission, true);
    assert.deepEqual(ghMatches[0].permissions, ['read', 'write']);
    assert.match(promptGh, /permissions=\[read,write\]/);
    assert.match(promptGh, /Write guardrail:/);

    const degHealth = registry.recordSkillHealth('github', { ok: false, error: 'selector missing' });
    assert.equal(degHealth.status, 'degraded');
    assert.equal(degHealth.failureCount, 1);
    const degradedPrompt = registry.formatMatchedSkillsPrompt('https://github.com/trending');
    assert.match(degradedPrompt, /health=degraded/);
    assert.match(degradedPrompt, /Health warning:/);

    const staleInfo = computeSkillHealth(null, {
      lastVerifiedAt: '2025-01-01',
      nowMs: Date.parse('2026-12-14T00:00:00Z'),
      staleDays: 45,
    });
    assert.equal(staleInfo.status, 'stale');
    assert.equal(computeSkillHealth(null, {}).status, 'unknown');
  } finally {
    registry.dispose();
    rmSync(root, { recursive: true, force: true });
  }
});
