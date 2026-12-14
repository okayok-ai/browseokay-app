const since = ['daily', 'weekly', 'monthly'].includes(String(params.since || '').toLowerCase())
  ? String(params.since).toLowerCase()
  : 'daily';
const language = String(params.language || '').trim().replace(/[^a-zA-Z0-9_+#.-]/g, '');
const parsedLimit = Number.parseInt(String(params.limit ?? '10'), 10);
const limit = Number.isFinite(parsedLimit) && parsedLimit > 0 ? Math.min(25, parsedLimit) : 10;

const pathPart = language ? `/trending/${encodeURIComponent(language)}` : '/trending';
const targetUrl = `https://github.com${pathPart}?since=${since}`;

const task = await taskSpace('github-trending');
const page = task.page('p1');
await page.goto(targetUrl);

const repos = await page.evaluate((max) =>
  [...document.querySelectorAll('article.Box-row')].slice(0, max).map((el, i) => {
    const link = el.querySelector('h2 a');
    const href = link?.getAttribute('href') || '';
    return {
      rank: i + 1,
      name: link?.textContent?.replace(/\s+/g, ' ').trim() || '',
      url: href ? new URL(href, location.origin).href : '',
      description: el.querySelector('p')?.textContent?.trim() || '',
      language: el.querySelector('[itemprop="programmingLanguage"]')?.textContent?.trim() || '',
      stars: el.querySelector('a[href$="/stargazers"]')?.textContent?.trim() || '',
      todayStars: el.querySelector('span.d-inline-block.float-sm-right')?.textContent?.trim() || '',
    };
  }),
  limit,
);

console.log(JSON.stringify({ url: targetUrl, since, count: repos.length, repos }, null, 2));
await task.finish({ keep: [] });
