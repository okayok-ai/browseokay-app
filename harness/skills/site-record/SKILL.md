---
name: site-record
description: Record a user's manual browser workflow non-blockingly via `browseokay record`, distill the captured semantic trace into a reusable progressive-disclosure Skill, and verify it in an isolated TaskSpace.
whenToUse: Use whenever the user wants to demonstrate/record a browser workflow and turn it into a reusable Skill or automation (e.g. "录制操作", "我操作一遍你记住", "做成 Skill", "record a browser workflow").
---

# Record & Distill a Browser Workflow Skill

Capture what the user actually does inside their live Browseokay browser Space without showing any blocking takeover scrim, then turn the semantic action trace into a verified, reusable progressive-disclosure Skill.

## Workflow

### 1. Start Non-Blocking Recording

Run `browseokay record start` (if `<browser_context>` already identifies a target Space, pass `--space <id>`; otherwise omit it to attach to the active user Space):

```bash
browseokay record start
```

Tell the user clearly:
- Recording is active in the background (`no blocking overlay`).
- They can click, type, select dropdowns, upload files, switch tabs, or navigate normally.
- Passwords and OTP/secret fields are automatically redacted to `[REDACTED]` by the sensor.
- Ask them to let you know when they finish (e.g. "录完了").

*(Optional check mid-way: `browseokay record status` shows `{ active, stepCount, lastStep }`.)*

### 2. Stop & Inspect Captured Trace

Once the user says they are done, run:

```bash
browseokay record stop
```

This returns clean JSON with:
- `steps[]`: coalesced `fill`, `click`, `select`, `check`, `upload`, `submit`, `press`, `tab_switch`, `navigate` with semantic anchors (`role`, `ariaLabel`, `text`, `selectors[]`), URLs, and `[REDACTED]` for sensitive inputs.
- `apiCalls[]`: passively observed same-origin JSON XHR/fetch endpoints (with cookies/tokens stripped, compact `responseSchema`, `signed` flag, and `replayHint`: `"safe_read_api"` | `"ui_only"` | `"ui_or_confirmed_write"`).
  - **Strict anti-bot safety rule**: ONLY promote `replayHint === "safe_read_api"` (clean unsigned `GET` JSON) to `page.fetch()` inside `scripts/*.mjs` fast paths. If an endpoint has `signed: true` or `replayHint === "ui_only"`, **NEVER** call `page.fetch()` directly—always replay through natural UI clicks/fills via Playwright-style `page` actions.

### 3. Denoise, Parameterize & Check Auth Boundaries

Before writing the Skill:
- **Denoise**: Remove accidental clicks, dead-ends, or redundant retries.
- **Parameterize**: Turn user-specific values (e.g. titles, search terms, form text) into named inputs (`{{title}}`, `{{query}}`, etc.).
- **Preserve privacy**: Never store literal credentials; if login/2FA is needed during replay, instruct the future run to use `await task.handOff()` or `await ego.fillTotp()`.

### 4. Write a Progressive-Disclosure Site Skill

Name recorded workflow Skills using `<site>-<action>` kebab-case (e.g. `xiaohongshu-publish`, `zhipin-filter-jobs`, `github-triage-issue`), and save under `$DSH_HOME/skills/<skill-name>/` by default (so Harness discovers it globally via `/` immediately; use `<workspace>/.dsh/skills/<skill-name>/` when project-scoped):
- Keep `$DSH_HOME/skills/<skill-name>/SKILL.md` concise (< 150 lines) with YAML frontmatter:
  - `name`: kebab-case workflow name (`<site>-<action>`, e.g. `xiaohongshu-publish`)
  - `description`: when this workflow applies and its core parameters
  - `domains`: target hostname(s) (e.g. `["creator.xiaohongshu.com"]`) so future agents can match it by URL
  - `permissions`: `["read"]` or `["read", "write"]`
  - `auth`: `"none"` | `"optional"` | `"required"`
  - `antiBot`: `"none"` | `"strict"`
  - `lastVerifiedAt`: `"YYYY-MM-DD"` verification date
- Document **Inputs**, **Prerequisites / Auth**, **Ordered Steps** (preferring `loc=role:...`, `aria-label`, or stable `selectors[0]`), and **Done Criteria**.
- For deterministic, repeatable workflows, also extract a parameterized fast-path script under `$DSH_HOME/skills/<skill-name>/scripts/<action>.mjs` reading `globalThis.params` (supporting optional `--arg spaceId=<id>` for in-place execution via `claimTaskSpace(spaceId)` + `task.userPage()`, and returning `{ ok, gated, selectorMiss }` so future agents fall back to `page.snapshot()` and offer a fix if selectors drift).
- Put large selector tables, field mappings, or branching sub-flows in `$DSH_HOME/skills/<skill-name>/references/` next to `SKILL.md`, loaded only when needed.

### 5. Verify by Replaying in an Isolated TaskSpace

Unless the workflow has irreversible side effects (publishing, payments, deleting — ask first or stop right before the final destructive submit), replay the distilled steps in an isolated `browseokay nodejs` `taskSpace(...)` run, confirm with `page.snapshot()`, and call `await task.finish({ keep: [] })`. Report the Skill path, parameters, and verification outcome to the user.
