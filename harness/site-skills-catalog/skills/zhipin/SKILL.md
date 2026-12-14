---
name: zhipin
description: Operate BOSS直聘 (www.zhipin.com) via Browseokay — inspect home navigation/categories/hot jobs, search and browse positions after user sign-in, and safely hand off login, security verification, or outbound chat/applications.
domains: ["www.zhipin.com", "zhipin.com"]
permissions: ["read", "write"]
auth: "required"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: Use whenever the user opens, references, or asks to search jobs, compare positions, inspect companies, or interact with BOSS直聘 (zhipin.com).
---

# BOSS直聘 (`www.zhipin.com`) Browser Skill

Safe, single-round, auth-aware guide for `www.zhipin.com` inside `browseokay nodejs`.

## 1. Mandatory Auth, Anti-Bot & Safety Rules

1. **Current Tab vs New Space**: When `<browser_context>` shows the user is ALREADY viewing `zhipin.com` in `id=<spaceId>`:
   - For read-only page summary -> run `browseokay read` silently.
   - For interactive search/testing -> if the user did not specify "当前页" vs "新开空间", ask via `ask_user_question` whether to run on their current page (`--arg spaceId=<spaceId>`) or in a new Space (omit `--arg spaceId`).
2. **Single-Round Auth & Security Gate (`handOff()` in the SAME round)**:
   - Unauthenticated visits to `/web/geek/jobs` redirect to `/web/user/?from=passport-zp...&_security_check=...`.
   - Whenever guest state (`a.header-login-btn`), `/web/user/`, slider/CAPTCHA, or `_security_check` is detected, call `await task.handOff()` immediately in that **same** round, stop, and ask the user to log in / verify manually. **NEVER** bypass CAPTCHAs or run another browser round before the user logs in.
3. **Gentle Pacing & Progressive Disclosure**: Keep requests sequential in one Space. Read [references/jobs-and-actions.md](references/jobs-and-actions.md) **only after** login succeeds; read [references/auth-and-home.md](references/auth-and-home.md) only if you need home-navigation selectors.
4. **Write Actions Require Explicit User Confirmation**: NEVER click `立即沟通`, send chat messages (`消息`), submit resumes (`投递简历`), or modify profile data unless explicitly asked.

## 2. Single-Round Fast Path (`scripts/search-jobs.mjs`)

For read-only page summaries on an already-open tab, run `browseokay read` first. For interactive search/testing in **one round** (no pre-checks with `which`/`--help`/`ls`), run:

```bash
browseokay nodejs --file "scripts/search-jobs.mjs" --arg spaceId=<spaceId> --arg keyword=前端开发工程师 --arg limit=10
```

- Pass `--arg spaceId=<spaceId>` when `zhipin.com` is already open in the user's Space (omit `spaceId` only when starting from another site).
- One round handles everything automatically: checks login/gate -> if unauthenticated, calls `task.handOff()` in-place immediately -> if authenticated, searches, waits for `.job-card-wrapper` or gate, returns structured JSON, and cleanly finishes without closing the user's tab.
