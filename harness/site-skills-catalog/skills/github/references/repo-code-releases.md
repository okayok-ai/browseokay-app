# GitHub Repository, Code, Releases & Profiles

Verified DOM selectors for `github.com/<owner>/<repo>`, file trees, README, Releases, and org/user profiles.

## 1. Repository Overview (`https://github.com/<owner>/<repo>`)

### Verified Selectors
- **Nav tabs** (`nav[aria-label="Repository"] a, #repository-container-header nav a`):
  - Code (`/<owner>/<repo>`)
  - Issues (`/<owner>/<repo>/issues`)
  - Pull requests (`/<owner>/<repo>/pulls`)
  - Actions (`/<owner>/<repo>/actions`)
  - Projects (`/<owner>/<repo>/projects`)
  - Security and quality (`/<owner>/<repo>/security`)
  - Insights (`/<owner>/<repo>/insights`)
- **Branch / tag picker button**: `#ref-picker-repos-header-ref-selector` (`[data-testid="anchor-button"]`)
- **File / folder list rows**: `tr.react-directory-row a.Link--primary`
- **README content**: `article.markdown-body` (or `[data-testid="readme"] article`)
- **Forks / Stars counters**: `#repo-network-counter`, `#repo-stars-counter-star`
- **Latest release link**: `a[href*="/releases/tag/"]`

### Extract Repo Summary + File Tree + README Lead
```js
await page.goto("https://github.com/" + ownerRepo);
await page.waitForSelector("#repository-container-header, main", { timeout: 15000 });
const summary = await page.evaluate(() => {
  const readme = document.querySelector('article.markdown-body, [data-testid="readme"] article');
  return {
    title: document.title,
    url: location.href,
    loggedInAs: document.querySelector('meta[name="user-login"]')?.content || "",
    branch: document.querySelector("#ref-picker-repos-header-ref-selector")?.textContent?.trim() || "",
    forks: document.querySelector("#repo-network-counter")?.getAttribute("title") ||
      document.querySelector("#repo-network-counter")?.textContent?.trim() || "",
    stars: document.querySelector("#repo-stars-counter-star")?.getAttribute("title") ||
      document.querySelector("#repo-stars-counter-star")?.textContent?.trim() || "",
    latestRelease: document.querySelector('a[href*="/releases/tag/"]')?.textContent?.replace(/\s+/g, " ").trim() || "",
    tabs: [...document.querySelectorAll('nav[aria-label="Repository"] a, #repository-container-header nav a')]
      .map((a) => ({ text: a.textContent?.replace(/\s+/g, " ").trim(), href: a.getAttribute("href") })),
    files: [...document.querySelectorAll("tr.react-directory-row a.Link--primary")]
      .slice(0, 20)
      .map((a) => ({ name: a.textContent?.trim(), href: a.getAttribute("href") })),
    readmeSnippet: readme?.innerText?.replace(/\n{3,}/g, "\n\n").trim().slice(0, 2500) || "",
  };
});
```

### Split README Cleanly by Heading Nodes (`h2` / `h3`)
Avoid `innerText.indexOf("SectionName")` — it often matches Table of Contents links at the top of the README and causes duplicate slices. Group sections by heading nodes instead:
```js
const sections = await page.evaluate(() => {
  const readme = document.querySelector('article.markdown-body, [data-testid="readme"] article');
  if (!readme) return [];
  const headings = [...readme.querySelectorAll("h1, h2, h3")];
  return headings.map((h, i) => {
    const next = headings[i + 1];
    const parts = [];
    const walker = document.createTreeWalker(readme, NodeFilter.SHOW_TEXT);
    let started = false;
    let node;
    while ((node = walker.nextNode())) {
      if (h.contains(node)) { started = true; continue; }
      if (next && next.contains(node)) break;
      if (started && node.textContent.trim()) parts.push(node.textContent.trim());
    }
    return {
      level: h.tagName,
      heading: h.textContent?.replace(/\s+/g, " ").trim(),
      text: parts.join(" ").slice(0, 1500),
    };
  });
});
```

## 2. Reading a Specific File
Navigate straight to `https://github.com/<owner>/<repo>/blob/<branch>/<path>` (or `https://raw.githubusercontent.com/<owner>/<repo>/<branch>/<path>` via `page.goto` / `page.fetch` for clean raw text of public repos).

## 3. Releases (`https://github.com/<owner>/<repo>/releases`)
- Release title links: `section h2 a, a.Link--primary[href*="/releases/tag/"]`
- Release notes bodies: `.markdown-body`

## 4. Org / User Profiles (`https://github.com/<owner>`)
- Profile title: `h1`
- Org navigation tabs: `nav[aria-label="Organization"] a` (`Overview`, `Repositories`, `Projects`, `Packages`, `People`)
- Pinned / listed repos: `span.repo, a[data-hovercard-type="repository"]`

## 5. Auth-Gated Repo Actions (Star / Watch / Fork)
Only execute when explicitly requested by the user:
1. Check `document.querySelector('meta[name="user-login"]')?.content`.
2. If empty (unauthenticated), `await task.handOff()` so the user signs in, then resume with `takeOverTaskSpace(...)`.
3. Once signed in, take a fresh `await page.snapshot()` and click the Star / Watch / Fork button from snapshot refs.
