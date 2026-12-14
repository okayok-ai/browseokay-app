---
name: github
description: Operate GitHub (github.com) via Browseokay — explore Trending, search repositories/code/issues/PRs, inspect repo files/README/releases, browse or triage Issues and Pull Requests, and safely gate write actions behind auth checks.
domains: ["github.com"]
permissions: ["read", "write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: Use whenever the user opens, references, or asks to search, inspect, summarize, star, comment on, or operate anything on github.com.
---

# GitHub Browser Skill

URL-first, DOM-verified automation guide for `github.com` running inside `browseokay nodejs`.

## 1. Auth & Safety Rules

- Check signed-in user once via `document.querySelector('meta[name="user-login"]')?.content || ""` inside `page.evaluate()`.
- **Read-only tasks** (Trending, Search, Repo/Code/README, Releases, viewing Issues/PRs) run autonomously without login.
- **Write actions** (Star/Unstar, Watch/Fork, New Issue, Comment, PR Review/Merge) MUST:
  1. Never run unless the user explicitly asked for that write action.
  2. If `meta[name="user-login"]` is empty (or GitHub redirects to `/login`), call `await task.handOff()`, end the round, and ask the user to sign in first.

## 2. Task Routing (Progressive Disclosure)

Prefer direct URL navigation over clicking menus, then extract structured data with `page.evaluate()` in one round. Load the matching reference file **only when needed**:

| User Intent | Direct URL Shortcut | Detailed Selectors & Recipes |
| --- | --- | --- |
| Daily/Weekly Trending | `https://github.com/trending?since=daily` | [references/search-and-trending.md](references/search-and-trending.md) |
| Search Repos / Code / Issues / PRs | `https://github.com/search?q=<q>&type=repositories` | [references/search-and-trending.md](references/search-and-trending.md) |
| Repo Overview, Files, README, Releases | `https://github.com/<owner>/<repo>` | [references/repo-code-releases.md](references/repo-code-releases.md) |
| Org / User Profile | `https://github.com/<owner>` | [references/repo-code-releases.md](references/repo-code-releases.md) |
| Browse/Filter Issues & Detail | `https://github.com/<owner>/<repo>/issues` | [references/issues-and-prs.md](references/issues-and-prs.md) |
| Browse PRs, Commits, Checks, Diffs | `https://github.com/<owner>/<repo>/pulls` | [references/issues-and-prs.md](references/issues-and-prs.md) |

## 3. Core Pattern & Fast Path (`browseokay nodejs`)

For GitHub Trending queries, run the deterministic fast-path script directly without hand-writing extraction code:

```bash
browseokay nodejs --file "scripts/trending.mjs" --arg since=daily --arg limit=10
```

*(Supports `since=daily|weekly|monthly`, optional `language=typescript`, and `limit=1..25`. If a fast-path script fails due to site DOM changes, fall back to `SKILL.md` / `page.snapshot()` and offer to update the script.)*

For other GitHub pages, invoke `browseokay nodejs` directly without spending a round on `which browseokay` / `--version`. Use one TaskSpace per user goal (`taskSpace("github-<topic>")`), batch navigation + extraction in one round, and finish with `await task.finish({ keep: [] })` when done:

```bash
browseokay nodejs <<'EOF'
const task = await taskSpace("github-inspect");
const page = task.page("p1");
await page.goto("https://github.com/trending?since=daily");
const top = await page.evaluate(() =>
  [...document.querySelectorAll("article.Box-row")].slice(0, 5).map((el) => ({
    repo: el.querySelector("h2 a")?.getAttribute("href"),
    desc: el.querySelector("p")?.textContent?.trim() || "",
    lang: el.querySelector('[itemprop="programmingLanguage"]')?.textContent?.trim() || "",
    stars: el.querySelector('a[href$="/stargazers"]')?.textContent?.trim() || "",
  }))
);
console.log(JSON.stringify(top, null, 2));
EOF
```

- **Prefer DOM extraction over `api.github.com`**: anonymous `page.fetch("https://api.github.com/...")` frequently hits 403 rate limits (`60 req/hr` per IP); only use `api.github.com` as a fallback when signed in or when a needed field is absent from the DOM.
- **Extract README by heading nodes, not `innerText.indexOf()`**: searching plain text often matches Table of Contents links at the top of a README and repeats sections (see heading-split recipe in [references/repo-code-releases.md](references/repo-code-releases.md)).
- Remember: `a.getAttribute("href")` may return an **absolute URL** (`https://github.com/...`) on React Issue/PR lists or a **relative path** (`/<owner>/<repo>`) on Trending/Repo pages—always normalize with `new URL(href, location.origin).href` before `page.goto()`.
