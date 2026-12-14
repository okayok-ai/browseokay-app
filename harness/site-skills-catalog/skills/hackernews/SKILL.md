---
name: hackernews
description: Extract top/new/ask/show stories, scores, comments, and discussion threads from Hacker News (news.ycombinator.com) via Browseokay.
domains: ["news.ycombinator.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: Use whenever the user opens, references, or asks to read stories, rankings, or comment threads on Hacker News (news.ycombinator.com).
---

# Hacker News Browser Skill

URL-first extraction patterns for `news.ycombinator.com` inside `browseokay nodejs`.

## Fast Path Script
Run the deterministic extractor directly with optional `section` (`news` | `newest` | `ask` | `show` | `best`) and `limit`:

```bash
browseokay nodejs --file "scripts/frontpage.mjs" --arg section=news --arg limit=15
```

If the user only wants the currently visible HN page content without opening a new tab, use `browseokay read`.

## Core URLs
- Front page: `https://news.ycombinator.com/`
- Newest / Ask / Show / Best: `/newest`, `/ask`, `/show`, `/best`
- Thread comments: `https://news.ycombinator.com/item?id=<id>`
