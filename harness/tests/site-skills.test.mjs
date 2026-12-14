import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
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
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
---
# GitHub`);
  assert.equal(inline.name, 'github');
  assert.equal(inline.description, 'Operate GitHub cleanly');
  assert.deepEqual(inline.domains, ['github.com', 'gist.github.com']);
  assert.deepEqual(inline.permissions, ['read', 'write']);
  assert.equal(inline.auth, 'optional');
  assert.equal(inline.antiBot, 'none');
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

test('SiteSkillRegistry prioritizes local over marketplace and installs marketplace skills safely', async () => {
  const root = mkdtempSync(join(tmpdir(), 'bok-site-skills-'));
  const userSkillsDir = join(root, 'user-skills');
  const seedPath = join(root, 'seed.json');
  mkdirSync(join(userSkillsDir, 'github'), { recursive: true });
  writeFileSync(
    join(userSkillsDir, 'github', 'SKILL.md'),
    `---\nname: github\ndescription: Local GitHub Skill\ndomains: ["github.com"]\npermissions: ["read", "write"]\nauth: "required"\nantiBot: "strict"\nlastVerifiedAt: "2026-12-14"\n---\n# Local GitHub\n`,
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

    const promptGh = registry.formatMatchedSkillsPrompt('https://github.com/trending', { spaceId: 57 });
    assert.match(promptGh, /<matched_site_skills domain="github\.com">/);
    assert.match(promptGh, /skill "github" \(local,/);
    assert.match(promptGh, /auth=required, antiBot=strict/);
    assert.match(promptGh, /trending\.mjs/);
    assert.match(promptGh, /Fast path:/);
    assert.match(promptGh, /In-place vs new-space choice:.*Space 57/);
    assert.match(promptGh, /ask_user_question/);
    assert.match(promptGh, /claimTaskSpace\(57\)/);
    assert.match(promptGh, /Auth guardrail:/);
    assert.match(promptGh, /Anti-bot guardrail:/);
    assert.match(promptGh, /which browseokay/);

    const hnBefore = registry.matchUrl('https://news.ycombinator.com/news');
    assert.equal(hnBefore.length, 1);
    assert.equal(hnBefore[0].source, 'marketplace');
    assert.equal(hnBefore[0].installed, false);

    await assert.rejects(() => registry.installMarketplaceSkill('../escape'), /invalid skill name/);
    await assert.rejects(() => registry.installMarketplaceSkill('unknown-skill'), /not found/);

    const installed = await registry.installMarketplaceSkill('hackernews');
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

test('SiteSkillRegistry supports cloud R2 index refresh, ETag 304, verified SHA-256 on-demand pull, update detection, and uninstall', async () => {
  const root = mkdtempSync(join(tmpdir(), 'bok-r2-skills-'));
  const userSkillsDir = join(root, 'user-skills');
  const cachePath = join(root, 'marketplace-cache.json');

  const pkgObjV1 = {
    schemaVersion: 1,
    slug: 'demo-site',
    version: '1.0.0',
    trustTier: 'official',
    domains: ['demo.example.com'],
    permissions: ['read'],
    auth: 'none',
    antiBot: 'none',
    lastVerifiedAt: '2026-12-14',
    files: {
      'SKILL.md': '---\nname: demo-site\ndescription: Demo\ndomains: ["demo.example.com"]\n---\n# Demo\n',
      'scripts/extract.mjs': 'console.log("ok");\n',
    },
  };
  const pkgBytesV1 = JSON.stringify(pkgObjV1);
  const shaV1 = createHash('sha256').update(pkgBytesV1, 'utf8').digest('hex');

  const pkgTampered = JSON.stringify({ ...pkgObjV1, files: { 'SKILL.md': 'tampered' } });
  const badHash = '0'.repeat(64);

  let mode = 'v1';
  let sawIfNoneMatch = '';
  const server = createServer((req, res) => {
    const reqUrl = String(req.url || '/');
    if (reqUrl === '/skills/index.v1.json') {
      sawIfNoneMatch = String(req.headers['if-none-match'] || '');
      if (mode === 'v1' && sawIfNoneMatch === '"etag-v1"') {
        res.statusCode = 304;
        res.end();
        return;
      }
      const version = mode === 'v2' ? '1.0.1' : '1.0.0';
      const etag = mode === 'v2' ? '"etag-v2"' : '"etag-v1"';
      res.setHeader('content-type', 'application/json');
      res.setHeader('etag', etag);
      res.end(
        JSON.stringify({
          schemaVersion: 1,
          basePackageUrl: `${baseUrl}/skills/packages`,
          skills: [
            {
              slug: 'demo-site',
              name: 'Demo Site',
              description: 'Demo site skill',
              domains: ['demo.example.com'],
              permissions: ['read'],
              auth: 'none',
              antiBot: 'none',
              trustTier: 'official',
              hasScripts: true,
              version,
              sha256: shaV1,
              lastVerifiedAt: '2026-12-14',
              packagePath: 'demo-site/1.0.0.json',
            },
            {
              slug: 'tampered-site',
              name: 'Tampered',
              description: 'Hash mismatch test',
              domains: ['bad.example.com'],
              trustTier: 'official',
              version: '1.0.0',
              sha256: badHash,
              packagePath: 'tampered-site/1.0.0.json',
            },
          ],
        }),
      );
      return;
    }
    if (reqUrl === '/skills/packages/demo-site/1.0.0.json') {
      res.setHeader('content-type', 'application/json');
      res.end(pkgBytesV1);
      return;
    }
    if (reqUrl === '/skills/packages/tampered-site/1.0.0.json') {
      res.setHeader('content-type', 'application/json');
      res.end(pkgTampered);
      return;
    }
    res.statusCode = 404;
    res.end('not found');
  });

  await new Promise((resolveListen) => server.listen(0, '127.0.0.1', resolveListen));
  const addr = server.address();
  const baseUrl = `http://127.0.0.1:${addr.port}`;

  const registry = new SiteSkillRegistry({
    userSkillsDir,
    marketplaceCachePath: cachePath,
    marketplaceUrl: `${baseUrl}/skills/index.v1.json`,
  });

  try {
    const okRefresh1 = await registry.refreshMarketplace();
    assert.equal(okRefresh1, true);
    assert.ok(existsSync(cachePath));

    const okRefresh304 = await registry.refreshMarketplace();
    assert.equal(okRefresh304, true);
    assert.equal(sawIfNoneMatch, '"etag-v1"');

    // Tampered package fails integrity check and leaves nothing on disk
    await assert.rejects(
      () => registry.installMarketplaceSkill('tampered-site'),
      /integrity mismatch/,
    );
    assert.equal(existsSync(join(userSkillsDir, 'tampered-site')), false);

    // Valid remote package downloads, verifies sha256, writes .installed.json
    const installed = await registry.installMarketplaceSkill('demo-site');
    assert.equal(installed.installed, true);
    assert.equal(installed.installedVersion, '1.0.0');
    assert.equal(installed.updateAvailable, false);
    assert.ok(existsSync(join(userSkillsDir, 'demo-site', '.installed.json')));

    // Simulate upstream bump -> updateAvailable flips true
    mode = 'v2';
    const okRefreshV2 = await registry.refreshMarketplace();
    assert.equal(okRefreshV2, true);
    const listed = registry.listInstalledSkills();
    const demoItem = listed.find((x) => x.name === 'demo-site');
    assert.ok(demoItem);
    assert.equal(demoItem.installedVersion, '1.0.0');
    assert.equal(demoItem.latestVersion, '1.0.1');
    assert.equal(demoItem.updateAvailable, true);

    // Uninstall removes cleanly
    const removed = registry.uninstallSkill('demo-site');
    assert.deepEqual(removed, { name: 'demo-site', removed: true });
    assert.equal(existsSync(join(userSkillsDir, 'demo-site')), false);
  } finally {
    registry.dispose();
    await new Promise((resolveClose) => server.close(resolveClose));
    rmSync(root, { recursive: true, force: true });
  }
});

test('shipped marketplace-seed.json contains >= 100 valid cross-industry CN/Global skills', () => {
  const seedPath = resolve(
    dirname(fileURLToPath(import.meta.url)),
    '../plugins/browser-context/marketplace-seed.json',
  );
  const seed = JSON.parse(readFileSync(seedPath, 'utf8'));
  assert.ok(Array.isArray(seed.skills) && seed.skills.length >= 100);

  const names = new Set();
  for (const s of seed.skills) {
    assert.match(s.name, /^[a-z0-9][a-z0-9-]{0,63}$/);
    assert.ok(!names.has(s.name), `duplicate skill: ${s.name}`);
    names.add(s.name);
    assert.ok(Array.isArray(s.domains) && s.domains.length > 0, `missing domains for ${s.name}`);
    assert.ok(typeof s.skillMd === 'string' && s.skillMd.length > 0, `missing skillMd for ${s.name}`);
    assert.ok(Array.isArray(s.permissions) && s.permissions.includes('read'), `invalid permissions for ${s.name}`);
    assert.ok(['none', 'optional', 'required'].includes(s.auth), `invalid auth for ${s.name}: ${s.auth}`);
    assert.ok(['none', 'strict'].includes(s.antiBot), `invalid antiBot for ${s.name}: ${s.antiBot}`);
    assert.ok(typeof s.lastVerifiedAt === 'string' && s.lastVerifiedAt.length >= 10, `missing lastVerifiedAt for ${s.name}`);
  }

  const root = mkdtempSync(join(tmpdir(), 'bok-seed-match-'));
  const registry = new SiteSkillRegistry({
    userSkillsDir: join(root, 'user-skills'),
    marketplaceSeedPath: seedPath,
    healthFilePath: join(root, 'health.json'),
  });
  try {
    const sampleUrls = [
      ['https://github.com/trending', 'github'],
      ['https://news.ycombinator.com/', 'hackernews'],
      ['https://www.bilibili.com/', 'bilibili'],
      ['https://www.zhipin.com/', 'zhipin'],
      ['https://www.smzdm.com/', 'smzdm'],
      ['https://arxiv.org/list/cs.AI/recent', 'arxiv'],
      ['https://www.eastmoney.com/', 'eastmoney'],
      ['https://huggingface.co/models', 'huggingface'],
      ['https://www.12306.cn/index/', '12306'],
      ['https://www.figma.com/community', 'figma'],
    ];
    for (const [url, expected] of sampleUrls) {
      const matched = registry.matchUrl(url);
      const hit = matched.find((m) => m.name === expected);
      assert.ok(
        hit,
        `expected "${expected}" to match ${url}, got: ${matched.map((m) => m.name).join(', ')}`,
      );
      assert.equal(hit.source, 'marketplace');
    }
  } finally {
    registry.dispose();
    rmSync(root, { recursive: true, force: true });
  }
});
