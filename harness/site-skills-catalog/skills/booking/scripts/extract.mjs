const rawSpaceId = params?.spaceId ?? args?.spaceId;
const parsedSpaceId = rawSpaceId !== undefined && rawSpaceId !== '' ? Number.parseInt(String(rawSpaceId), 10) : NaN;
const useExistingSpace = Number.isInteger(parsedSpaceId) && parsedSpaceId > 0;

const parsedLimit = Number.parseInt(String(params?.limit ?? args?.limit ?? '10'), 10);
const limit = Number.isFinite(parsedLimit) && parsedLimit > 0 ? Math.min(25, parsedLimit) : 10;
const defaultUrl = "https://www.booking.com/index.zh-cn.html?aid=304142&label=mkt123sc-31b4fd9a-dc62-4a41-9529-a66d1d65ffc0";
const allowedDomains = ["booking.com","www.booking.com"];
const explicitUrl = String(params?.url ?? args?.url ?? '').trim();
const requestedUrl = explicitUrl || defaultUrl;

let targetUrl = defaultUrl;
try {
  const u = new URL(requestedUrl);
  const host = u.hostname.toLowerCase().replace(/^www\./, '');
  const okHost = allowedDomains.some((d) => {
    const clean = d.toLowerCase().replace(/^\*\./, '').replace(/^www\./, '');
    return host === clean || host.endsWith('.' + clean);
  });
  if ((u.protocol === 'https:' || u.protocol === 'http:') && okHost) {
    targetUrl = u.toString();
  }
} catch {
  targetUrl = defaultUrl;
}

const selector = "main ul li a[href]";
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const task = useExistingSpace
  ? await claimTaskSpace(parsedSpaceId)
  : await taskSpace("booking-extract");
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
    const curHost = new URL(String(currentUrl || '')).hostname.toLowerCase().replace(/^www\./, '');
    onAllowedCurrent = allowedDomains.some((d) => {
      const clean = d.toLowerCase().replace(/^\*\./, '').replace(/^www\./, '');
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
    const clean = (s) => (s || '').replace(/\s+/g, ' ').trim();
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

  console.log(JSON.stringify({ site: "booking", spaceId: task.spaceId, ...data }, null, 2));
} finally {
  if (!handedOff) {
    await task.finish({ keep: [] }).catch(() => {});
  }
}
