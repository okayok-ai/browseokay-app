#!/usr/bin/env node
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const CATALOG_DIR = dirname(fileURLToPath(import.meta.url));
const ROSTER_PATH = join(CATALOG_DIR, 'roster.json');
const SKILLS_OUT_DIR = join(CATALOG_DIR, 'skills');
const MARKETPLACE_SEED_PATH = resolve(CATALOG_DIR, '../plugins/browser-context/marketplace-seed.json');
const PROBES_DIR = process.env.SITE_PROBES_DIR || join(CATALOG_DIR, '.probes');
const DSH_SKILLS_DIR =
  process.env.DSH_SKILLS_DIR ||
  join(homedir(), 'Library/Application Support/Browseokay-Dev/Default/browseokay_harness_data/skills');

const DOWNGRADED_NO_SCRIPT = new Set(['gitlab', 'behance']);

const STRICT_ANTIBOT_SITES = new Set([
  'zhipin', 'xiaohongshu', 'douyin', 'taobao', 'jd', 'pinduoduo', 'dianping',
  'qichacha', 'lagou', 'liepin', 'maimai', 'weibo', 'amazon', 'ebay', 'etsy',
  'booking', 'airbnb', 'linkedin', 'indeed', 'glassdoor', 'x', 'cloudflare-docs',
  'reuters', 'ctrip', 'qunar', '12306', 'v2ex', 'reddit', 'coingecko',
  'producthunt', 'skyscanner', 'aliexpress', 'mafengwo', 'yuque', 'asana',
  'trello', 'spotify', 'thepaper', 'techcrunch', 'npmjs', 'modelscope', 'bilibili',
]);

const AUTH_REQUIRED_SITES = new Set([
  'zhipin', 'lagou', 'liepin', 'maimai', 'qichacha', 'linkedin', 'wellfound',
  'feishu', 'dingtalk', 'shimo', 'wps', 'notion', 'linear', 'asana', 'trello',
  'airtable', 'deepseek', 'kimi', 'qwen', 'zhipuai', 'poe', 'xiaohongshu', 'x',
  'taobao', 'jd', 'pinduoduo', 'dianping', '12306', 'ctrip', 'qunar', 'douyin',
  'spotify',
]);

function inferAuth(site, probe) {
  if (probe?.gateType === 'login_wall' || AUTH_REQUIRED_SITES.has(site.name)) {
    return 'required';
  }
  if (Array.isArray(site.permissions) && site.permissions.includes('write')) {
    return 'optional';
  }
  return 'none';
}

function inferAntiBot(site, probe) {
  if (probe?.gateType === 'waf_or_captcha' || STRICT_ANTIBOT_SITES.has(site.name)) {
    return 'strict';
  }
  return 'none';
}

function ensureFrontmatterFields(markdown, fields) {
  const match = String(markdown || '').match(/^---\r?\n([\s\S]*?)\r?\n---([\s\S]*)$/);
  if (!match) return markdown;
  const fmLines = match[1].split(/\r?\n/).filter((l) => !/^(auth|antiBot):/.test(l));
  const idx = fmLines.findIndex((l) => /^lastVerifiedAt:/.test(l));
  const inserts = [
    `auth: ${JSON.stringify(fields.auth)}`,
    `antiBot: ${JSON.stringify(fields.antiBot)}`,
  ];
  if (idx !== -1) {
    fmLines.splice(idx, 0, ...inserts);
  } else {
    fmLines.push(...inserts);
  }
  return `---\n${fmLines.join('\n')}\n---${match[2]}`;
}

const INDUSTRY_LABELS = {
  'search-knowledge': '搜索与百科知识 (Search & Knowledge)',
  'developer-opensource': '开发者与开源托管 (Developer & Open Source)',
  'cloud-tech-docs': '云计算与技术文档 (Cloud & Tech Docs)',
  'ai-platforms': 'AI 模型与智能体 (AI Platforms)',
  'social-community': '社交媒体与社区 (Social & Communities)',
  'video-audio': '视频、直播与音频 (Video & Audio)',
  'news-media': '科技、财经与新闻阅读 (Tech & News Media)',
  'jobs-corporate': '职场招聘与企业查询 (Jobs & Corporate)',
  'ecommerce-local': '电商消费与本地生活 (E-commerce & Local Life)',
  'travel-maps': '出行、地图与旅游 (Travel & Maps)',
  'docs-collaboration': '文档、办公与协作 (Docs & Collaboration)',
  'design-finance': '设计与金融加密 (Design & Finance)',
};

function yamlSafeString(str) {
  return JSON.stringify(String(str || '').replace(/[\r\n]+/g, ' ').trim());
}

function buildExtractScript(site, probe) {
  const selector = probe.contentList.selector;
  const defaultUrl = probe.finalUrl && probe.finalUrl.startsWith('http') ? probe.finalUrl : site.entryUrl;
  const allowedDomains = JSON.stringify(site.domains);
  return `const rawSpaceId = params?.spaceId ?? args?.spaceId;
const parsedSpaceId = rawSpaceId !== undefined && rawSpaceId !== '' ? Number.parseInt(String(rawSpaceId), 10) : NaN;
const useExistingSpace = Number.isInteger(parsedSpaceId) && parsedSpaceId > 0;

const parsedLimit = Number.parseInt(String(params?.limit ?? args?.limit ?? '10'), 10);
const limit = Number.isFinite(parsedLimit) && parsedLimit > 0 ? Math.min(25, parsedLimit) : 10;
const defaultUrl = ${JSON.stringify(defaultUrl)};
const allowedDomains = ${allowedDomains};
const explicitUrl = String(params?.url ?? args?.url ?? '').trim();
const requestedUrl = explicitUrl || defaultUrl;

let targetUrl = defaultUrl;
try {
  const u = new URL(requestedUrl);
  const host = u.hostname.toLowerCase().replace(/^www\\./, '');
  const okHost = allowedDomains.some((d) => {
    const clean = d.toLowerCase().replace(/^\\*\\./, '').replace(/^www\\./, '');
    return host === clean || host.endsWith('.' + clean);
  });
  if ((u.protocol === 'https:' || u.protocol === 'http:') && okHost) {
    targetUrl = u.toString();
  }
} catch {
  targetUrl = defaultUrl;
}

const selector = ${JSON.stringify(selector)};
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const task = useExistingSpace
  ? await claimTaskSpace(parsedSpaceId)
  : await taskSpace(${JSON.stringify(`${site.name}-extract`)});
const page = useExistingSpace ? task.userPage() : task.page('p1');

let handedOff = false;
try {
  try {
    const { targetInfo } = await page.cdp('Target.getTargetInfo');
    const origin = new URL(targetUrl).origin;
    await page.cdp('Browser.setPermission', {
      permission: { name: 'notifications' },
      setting: 'denied',
      origin,
      browserContextId: targetInfo?.browserContextId,
    }).catch(() => {});
  } catch {}

  const currentUrl = await page.url().catch(() => '');
  let onAllowedCurrent = false;
  try {
    const curHost = new URL(String(currentUrl || '')).hostname.toLowerCase().replace(/^www\\./, '');
    onAllowedCurrent = allowedDomains.some((d) => {
      const clean = d.toLowerCase().replace(/^\\*\\./, '').replace(/^www\\./, '');
      return curHost === clean || curHost.endsWith('.' + clean);
    });
  } catch {}

  if (!useExistingSpace || !onAllowedCurrent || explicitUrl) {
    try {
      await page.goto(targetUrl, { timeout: 22000 });
    } catch (ge) {
      const msg = String(ge?.message || ge);
      if (!/navigation committed|interactive/i.test(msg)) {
        throw ge;
      }
    }
  }
  try {
    await page.waitForSelector(selector, { timeout: 6000 });
  } catch {
    await sleep(1600);
  }

  const data = await page.evaluate(({ sel, max }) => {
    const clean = (s) => (s || '').replace(/\\s+/g, ' ').trim();
    const title = clean(document.title);
    const bodyLower = clean(document.body?.innerText || '').slice(0, 2000).toLowerCase();
    const wafRe = /just a moment|attention required|checking your browser|cf-browser-verification|turnstile|access denied|verify you are human|人机验证|安全验证|滑动验证/;
    if (wafRe.test(title.toLowerCase()) || wafRe.test(bodyLower) || document.querySelector('iframe[src*="challenges.cloudflare.com"], .cf-turnstile')) {
      return { ok: false, gated: true, gateType: 'waf_or_captcha', selectorMiss: false, url: location.href, title, count: 0, items: [] };
    }
    const els = [...document.querySelectorAll(sel)];
    const seen = new Set();
    const items = [];
    for (const el of els) {
      const text = clean(el.textContent);
      const href = el.href || (el.getAttribute('href') ? new URL(el.getAttribute('href'), location.origin).href : '');
      if (!href || !href.startsWith('http') || text.length < 6 || text.length > 180) continue;
      if (/^(登录|注册|更多|首页|下一页|上一页|sign in|log in|more|home|about|privacy|terms)$/i.test(text)) continue;
      if (seen.has(href)) continue;
      seen.add(href);
      items.push({ rank: items.length + 1, title: text, href });
      if (items.length >= max) break;
    }
    return { ok: items.length > 0, gated: false, gateType: 'none', selectorMiss: items.length === 0, url: location.href, title, selector: sel, count: items.length, items };
  }, { sel: selector, max: limit });

  if (data.gated) {
    await task.handOff();
    handedOff = true;
  }

  console.log(JSON.stringify({ site: ${JSON.stringify(site.name)}, spaceId: task.spaceId, ...data }, null, 2));
} finally {
  if (!handedOff) {
    await task.finish({ keep: [] }).catch(() => {});
  }
}
`;
}

function buildGenericSkillMd(site, probe, hasExtractScript) {
  const industryLabel = INDUSTRY_LABELS[site.industry] || site.industry;
  const auth = inferAuth(site, probe);
  const antiBot = inferAntiBot(site, probe);
  const whenToUse =
    site.region === 'cn'
      ? `当用户打开、引用或请求搜索、读取、总结或操作 ${site.displayName}（${site.domains[0]}）时使用。`
      : `Use whenever the user opens, references, or asks to read, search, or operate ${site.displayName} (${site.domains[0]}).`;

  const lines = [
    '---',
    `name: ${site.name}`,
    `description: ${yamlSafeString(site.description)}`,
    `domains: ${JSON.stringify(site.domains)}`,
    `permissions: ${JSON.stringify(site.permissions || ['read'])}`,
    `auth: ${JSON.stringify(auth)}`,
    `antiBot: ${JSON.stringify(antiBot)}`,
    `lastVerifiedAt: "2026-12-14"`,
    `whenToUse: ${yamlSafeString(whenToUse)}`,
    '---',
    '',
    `# ${site.displayName} (${site.domains[0]})`,
    '',
    `- **行业 / 分类**: ${industryLabel} (${site.region.toUpperCase()})`,
    `- **登录与风控**: \`auth=${auth}\` · \`antiBot=${antiBot}\` · 实测入口 \`${probe.finalUrl || site.entryUrl}\` (\`${probe.gateType}\`)`,
    '',
    '## 1. 认证与合规边界',
    '',
  ];

  if (probe.gateType === 'waf_or_captcha') {
    lines.push(
      `- **探测实况 (` + '`' + `waf_or_captcha` + '`' + `)**: 该站对无状态自动化访问触发了风控/人机校验（\`${(probe.gateReason || probe.title || 'Challenge').replace(/`/g, "'")}\`）。`,
      '- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。',
      '- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。',
    );
  } else if (probe.gateType === 'login_wall') {
    lines.push(
      `- **探测实况 (` + '`' + `login_wall` + '`' + `)**: 目标页面需要登录认证或存在登录墙拦截（\`${(probe.gateReason || probe.title || 'Login required').replace(/`/g, "'")}\`）。`,
      '- **先交接再读取**: 若用户当前标签页已登录，优先使用 `browseokay read` 或 `claimTaskSpace()` 直接读取；若提示登录，请立即调用 `await task.handOff()` 交给用户扫码或输入凭据，禁止猜测密码或绕过。',
    );
  } else {
    lines.push(
      '- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。',
    );
    if ((site.permissions || []).includes('write')) {
      lines.push(
        '- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。',
      );
    } else {
      lines.push(
        '- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。',
      );
    }
  }

  lines.push('', '## 2. 推荐浏览与提取模式', '');

  if (hasExtractScript) {
    lines.push(
      '### Fast Path 脚本（已实测通过）',
      '',
      '```bash',
      `browseokay nodejs --file "scripts/extract.mjs" --arg limit=10`,
      '```',
      '',
      `- 验证选择器: \`${probe.contentList.selector}\`（实测首页提取 ${probe.contentList.count} 条记录）。`,
      '- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。',
      '',
    );
  } else {
    lines.push(
      '### 交互与快照模式',
      '',
      '> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。',
      '',
      '```bash',
      'browseokay nodejs <<\'EOF\'',
      '// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();',
      `const task = await taskSpace(${JSON.stringify(`${site.name}-browse`)});`,
      'const page = task.page("p1");',
      `await page.goto(${JSON.stringify(probe.finalUrl || site.entryUrl)});`,
      'console.log(await page.snapshot());',
      'EOF',
      '```',
      '',
    );
  }

  if (site.searchUrlTemplate || probe.searchInput || (probe.navLinks && probe.navLinks.length > 0)) {
    lines.push('## 3. 实测页面锚点与快捷入口', '');
    if (site.searchUrlTemplate) {
      lines.push(`- **URL 直达搜索**: \`${site.searchUrlTemplate}\``);
    }
    if (probe.searchInput?.selector) {
      lines.push(
        `- **页面搜索框**: \`${probe.searchInput.selector}\`${probe.searchInput.placeholder ? `（占位符: \`${probe.searchInput.placeholder}\`）` : ''}`,
      );
    }
    if (Array.isArray(probe.navLinks) && probe.navLinks.length > 0) {
      lines.push('- **常用入口链接**:');
      for (const nav of probe.navLinks.slice(0, 5)) {
        const cleanTitle = String(nav.text || '').replace(/[\r\n|]+/g, ' ').slice(0, 40);
        lines.push(`  - [${cleanTitle}](${nav.href})`);
      }
    }
    lines.push('');
  }

  return lines.join('\n');
}

function main() {
  const roster = JSON.parse(readFileSync(ROSTER_PATH, 'utf8'));
  const existingSeed = JSON.parse(readFileSync(MARKETPLACE_SEED_PATH, 'utf8'));
  const seedMap = new Map((existingSeed.skills || []).map((s) => [s.name, s]));

  rmSync(SKILLS_OUT_DIR, { recursive: true, force: true });
  mkdirSync(SKILLS_OUT_DIR, { recursive: true });

  let generated = 0;
  let withScripts = 0;
  let openCount = 0;
  let loginCount = 0;
  let wafCount = 0;

  for (const site of roster.primary) {
    const probePath = join(PROBES_DIR, `${site.name}.json`);
    if (!existsSync(probePath)) {
      throw new Error(`Missing probe file for primary site "${site.name}" at ${probePath}`);
    }
    const probe = JSON.parse(readFileSync(probePath, 'utf8'));
    if (!probe.reachable) {
      throw new Error(`Primary site "${site.name}" is marked unreachable in ${probePath}`);
    }

    if (probe.gateType === 'login_wall') loginCount++;
    else if (probe.gateType === 'waf_or_captcha') wafCount++;
    else openCount++;

    const dir = join(SKILLS_OUT_DIR, site.name);
    mkdirSync(dir, { recursive: true });

    // Preserve hand-crafted verified skills for github / hackernews / bilibili / zhipin
    if (site.name === 'github' && existsSync(join(DSH_SKILLS_DIR, 'github', 'SKILL.md'))) {
      let md = readFileSync(join(DSH_SKILLS_DIR, 'github', 'SKILL.md'), 'utf8');
      md = md.replace(/"[^"]*\/skills\/github\/scripts\/trending\.mjs"/, '"scripts/trending.mjs"');
      writeFileSync(join(dir, 'SKILL.md'), md, 'utf8');
      mkdirSync(join(dir, 'scripts'), { recursive: true });
      writeFileSync(
        join(dir, 'scripts', 'trending.mjs'),
        readFileSync(join(DSH_SKILLS_DIR, 'github', 'scripts', 'trending.mjs'), 'utf8'),
        'utf8',
      );
      const refSrcDir = join(DSH_SKILLS_DIR, 'github', 'references');
      if (existsSync(refSrcDir)) {
        mkdirSync(join(dir, 'references'), { recursive: true });
        for (const f of readdirSync(refSrcDir)) {
          if (f.endsWith('.md')) {
            writeFileSync(join(dir, 'references', f), readFileSync(join(refSrcDir, f), 'utf8'), 'utf8');
          }
        }
      }
      generated++;
      withScripts++;
      continue;
    }

    if (site.name === 'zhipin' && existsSync(join(DSH_SKILLS_DIR, 'zhipin', 'SKILL.md'))) {
      let zhipinMd = readFileSync(join(DSH_SKILLS_DIR, 'zhipin', 'SKILL.md'), 'utf8');
      zhipinMd = zhipinMd.replace(/"[^"]*\/skills\/zhipin\/scripts\/search-jobs\.mjs"/, '"scripts/search-jobs.mjs"');
      writeFileSync(join(dir, 'SKILL.md'), zhipinMd, 'utf8');
      const scriptSrcDir = join(DSH_SKILLS_DIR, 'zhipin', 'scripts');
      if (existsSync(scriptSrcDir)) {
        mkdirSync(join(dir, 'scripts'), { recursive: true });
        for (const f of readdirSync(scriptSrcDir)) {
          if (/\.(m?js)$/i.test(f)) {
            writeFileSync(join(dir, 'scripts', f), readFileSync(join(scriptSrcDir, f), 'utf8'), 'utf8');
          }
        }
        withScripts++;
      }
      const refSrcDir = join(DSH_SKILLS_DIR, 'zhipin', 'references');
      if (existsSync(refSrcDir)) {
        mkdirSync(join(dir, 'references'), { recursive: true });
        for (const f of readdirSync(refSrcDir)) {
          if (f.endsWith('.md')) {
            writeFileSync(join(dir, 'references', f), readFileSync(join(refSrcDir, f), 'utf8'), 'utf8');
          }
        }
      }
      generated++;
      continue;
    }

    if (site.name === 'hackernews' && seedMap.has('hackernews')) {
      const hn = seedMap.get('hackernews');
      writeFileSync(
        join(dir, 'SKILL.md'),
        ensureFrontmatterFields(hn.skillMd, { auth: 'none', antiBot: 'none' }),
        'utf8',
      );
      if (hn.scripts) {
        mkdirSync(join(dir, 'scripts'), { recursive: true });
        for (const [k, v] of Object.entries(hn.scripts)) {
          writeFileSync(join(dir, 'scripts', k), v, 'utf8');
        }
        withScripts++;
      }
      generated++;
      continue;
    }

    if (site.name === 'bilibili' && seedMap.has('bilibili')) {
      const bili = seedMap.get('bilibili');
      writeFileSync(
        join(dir, 'SKILL.md'),
        ensureFrontmatterFields(bili.skillMd, { auth: 'optional', antiBot: 'strict' }),
        'utf8',
      );
      if (bili.references) {
        mkdirSync(join(dir, 'references'), { recursive: true });
        for (const [k, v] of Object.entries(bili.references)) {
          writeFileSync(join(dir, 'references', k), v, 'utf8');
        }
      }
      if (probe.gateType === 'none' && probe.contentList?.count >= 3 && probe.contentList?.selector) {
        mkdirSync(join(dir, 'scripts'), { recursive: true });
        writeFileSync(join(dir, 'scripts', 'extract.mjs'), buildExtractScript(site, probe), 'utf8');
        withScripts++;
      }
      generated++;
      continue;
    }

    const canScript =
      !DOWNGRADED_NO_SCRIPT.has(site.name) &&
      probe.gateType === 'none' &&
      Boolean(probe.contentList && probe.contentList.count >= 3 && probe.contentList.selector);

    const skillMd = buildGenericSkillMd(site, probe, canScript);
    writeFileSync(join(dir, 'SKILL.md'), skillMd, 'utf8');
    if (canScript) {
      mkdirSync(join(dir, 'scripts'), { recursive: true });
      writeFileSync(join(dir, 'scripts', 'extract.mjs'), buildExtractScript(site, probe), 'utf8');
      withScripts++;
    }
    generated++;
  }

  console.log(
    JSON.stringify(
      {
        generated,
        withScripts,
        gateBreakdown: { open: openCount, login_wall: loginCount, waf_or_captcha: wafCount },
      },
      null,
      2,
    ),
  );
}

main();
