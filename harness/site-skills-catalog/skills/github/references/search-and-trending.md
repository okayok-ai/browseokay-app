# GitHub Search & Trending Reference

Verified DOM selectors and extraction recipes for `github.com/trending` and `github.com/search`.

## 1. Trending (`https://github.com/trending`)

### URL Parameters
- Language: `https://github.com/trending/<language>` (e.g. `/trending/typescript`, `/trending/python`)
- Timeframe: `?since=daily` | `?since=weekly` | `?since=monthly`
- Filter dropdowns (if changing interactively):
  - `#select-menu-spoken-language`
  - `#select-menu-language`
  - `#select-menu-date`

### Verified Selectors & Extraction
- Card container: `article.Box-row`
- Repo link: `h2 a` (`getAttribute("href")` returns `/<owner>/<repo>`)
- Description: `p`
- Programming language: `[itemprop="programmingLanguage"]`
- Total stars link: `a[href$="/stargazers"]`

```js
await page.goto("https://github.com/trending?since=daily");
const repos = await page.evaluate(() =>
  [...document.querySelectorAll("article.Box-row")].slice(0, 10).map((el, i) => {
    const link = el.querySelector("h2 a");
    return {
      rank: i + 1,
      name: link?.textContent?.replace(/\s+/g, " ").trim(),
      url: link ? new URL(link.getAttribute("href"), location.origin).href : "",
      description: el.querySelector("p")?.textContent?.trim() || "",
      language: el.querySelector('[itemprop="programmingLanguage"]')?.textContent?.trim() || "",
      stars: el.querySelector('a[href$="/stargazers"]')?.textContent?.trim() || "",
    };
  })
);
console.log(JSON.stringify(repos, null, 2));
```

## 2. Global Search (`https://github.com/search`)

### URL Shortcut (Fastest)
Navigate directly with URL query params:
- `type=repositories` | `type=code` | `type=issues` | `type=pullrequests` | `type=discussions` | `type=ai_resources`
- Qualitative qualifiers inside `q`: `language:TypeScript`, `stars:>1000`, `org:deepseek-ai`, etc.
- Example: `https://github.com/search?q=browser+agent+language%3ATypeScript&type=repositories`

### Verified Selectors
- Global search trigger button (on header): `button[aria-label*="Search or jump to"]`
- Results container: `[data-testid="results-list"]` (wait for `[data-testid="results-list"], div[data-hpc]` after `goto`)
- Result title links: `[data-testid="results-list"] h3 a, .search-title a`
- Sidebar type & language facets: `a[href*="/search?q="]`

```js
await page.goto("https://github.com/search?q=" + encodeURIComponent(query) + "&type=repositories");
await page.waitForSelector('[data-testid="results-list"], div[data-hpc]', { timeout: 15000 });
const results = await page.evaluate(() =>
  [...document.querySelectorAll('[data-testid="results-list"] h3 a, .search-title a')]
    .slice(0, 10)
    .map((a) => ({
      title: a.textContent?.trim(),
      url: new URL(a.getAttribute("href"), location.origin).href,
    }))
);
console.log(JSON.stringify(results, null, 2));
```
