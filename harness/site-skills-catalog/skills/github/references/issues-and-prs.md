# GitHub Issues & Pull Requests Reference

Verified DOM selectors for GitHub's React Issues UI and Pull Requests UI.

## 1. Issues (`https://github.com/<owner>/<repo>/issues`)

### Verified Selectors
- **Search / filter box**: `#issues-index-filter-input` (`placeholder="Search issues"`)
- **State filters**: `a[href*="state%3Aopen"]`, `a[href*="state%3Aclosed"]`
- **Issue row links**: `a[data-testid="issue-listitem-title-link"]`
  *(Note: `href` is often already absolute `https://github.com/...` — normalize with `new URL(href, location.origin).href`.)*
- **Dropdown filters**: `[data-testid="labels-anchor-button"]`, `[data-testid="milestones-anchor-button"]`
- **New issue trigger**: link/button matching `New issue` (redirects to `/login` when signed out)

### Extract Issues List
```js
await page.goto("https://github.com/" + ownerRepo + "/issues");
await page.waitForSelector('a[data-testid="issue-listitem-title-link"]', { timeout: 15000 });
const issues = await page.evaluate(() =>
  [...document.querySelectorAll('a[data-testid="issue-listitem-title-link"]')]
    .slice(0, 15)
    .map((a) => ({
      title: a.textContent?.replace(/\s+/g, " ").trim(),
      url: new URL(a.getAttribute("href"), location.origin).href,
    }))
);
```

### Issue Detail (`/<owner>/<repo>/issues/<number>`)
- Status badge: `[data-testid="header-state"]` (e.g. `Open`, `Closed`, `Backlog`)
- Title: `[data-testid="issue-title"], bdi.js-issue-title, h1`
- Body & comment thread: `[data-testid="issue-body"] .markdown-body`, `.markdown-body`

## 2. Pull Requests (`https://github.com/<owner>/<repo>/pulls`)

### Verified Selectors
- **Search / filter box**: `#repo-pulls-dashboard-filter-input` (`placeholder="Search pull requests"`)
- **State filters**: `a[href*="state%3Aopen"]`, `a[href*="state%3Aclosed"]`
- **PR row links**: `a[data-testid="listitem-title-link"], a[id^="issue_"][id$="_link"]`

### Extract PRs List
```js
await page.goto("https://github.com/" + ownerRepo + "/pulls");
await page.waitForSelector('a[data-testid="listitem-title-link"], a[id^="issue_"]', { timeout: 15000 });
const prs = await page.evaluate(() =>
  [...document.querySelectorAll('a[data-testid="listitem-title-link"], a[id^="issue_"][id$="_link"]')]
    .filter((a) => /\/pull\/\d+$/.test(a.getAttribute("href") || ""))
    .slice(0, 15)
    .map((a) => ({
      title: a.textContent?.replace(/\s+/g, " ").trim(),
      url: new URL(a.getAttribute("href"), location.origin).href,
    }))
);
```

### PR Detail (`/<owner>/<repo>/pull/<number>`)
- **Sub-navigation tabs**:
  - Conversation: `/<owner>/<repo>/pull/<number>`
  - Commits: `/<owner>/<repo>/pull/<number>/commits`
  - Checks: `/<owner>/<repo>/pull/<number>/checks`
  - Files changed: `/<owner>/<repo>/pull/<number>/files`
- Title: `.js-issue-title, [data-testid="issue-title"], h1`
- State: `.State, [data-testid="header-state"], span[title^="Status:"]`

## 3. Authenticated Issue/PR Writes (Comment / New Issue / Review)
Before submitting any comment, issue, or PR review:
1. Check `meta[name="user-login"]`. If empty, call `await task.handOff()`, end the round, and ask the user to log in.
2. Require explicit user confirmation for publishing an issue, comment, or approving/merging a PR.
