---
name: browseokay
description: Operate, inspect, and automate Browseokay Browser via the `browseokay` CLI (TaskSpace JS scripts, active tab context, non-blocking recording, 2FA TOTP, bookmarks, NTP, and prefs).
whenToUse: Use whenever the user asks to browse, inspect, automate, or interact with web pages in Browseokay Browser, manage Browseokay bookmarks/NTP/prefs, or read active browser context.
---

# Browseokay Browser CLI Guide

Operate Browseokay Browser through the `browseokay` CLI (`PATH` already includes it). Run multi-step JavaScript scripts in one round via `browseokay nodejs`, or inspect/manage browser workspace state with subcommands.

For the full, runtime-matched TaskSpace / Page / mouse / keyboard / CDP reference, run:

```bash
browseokay skill
```

## Quick Start

### 1. Read the User's Active Tab Zero-Invasively (`browseokay read`)

To read the active browser tab (text, headings, tables, links) **without** opening a new tab or showing an Agent takeover overlay:

```bash
browseokay read
```

Inside `browseokay nodejs`, `await ego.readActiveTab()` provides the same read-only snapshot object (`{ ok, url, title, headings, text, links, tables }`).

### 2. Current Tab vs New Space Policy (`claimTaskSpace` vs `taskSpace`)

1. **Pure read-only summary** of the active tab -> run `browseokay read` (or `ego.readActiveTab()`) silently without asking or opening a new Space.
2. **User is ALREADY on the target site** (`id=<spaceId>` in `<browser_context>`) and asks for interactive actions/tests -> if they did not specify "当前页" vs "新开空间", ask via `ask_user_question` whether to act in the current tab or open a new Space. When acting in-place:

```js
const task = await claimTaskSpace(spaceId);
const page = task.userPage();
// Check login/gate + act + wait + snapshot in ONE round.
// If login/CAPTCHA is required, call `await task.handOff()` in the same round.
// Otherwise call `await task.finish({ keep: [] })` to return control without closing user tabs.
```

3. **Target site is NOT currently open** in the active/pinned tab -> open a separate background Space with `taskSpace(...)` without interrupting the user's current view.

### 3. Automate or Extract Across Pages (`browseokay nodejs`)

Run a multi-step browser script in Node.js (top-level `await` supported, ES module runtime):

```bash
browseokay nodejs <<'EOF'
const task = await taskSpace("inspect example");
const page = task.page("p1");
await page.goto("https://example.com");
console.log(await page.snapshot());
EOF
```

For reusable Skill `scripts/*.mjs` files, pass the script file and parameters directly (`globalThis.params` / `globalThis.args`):

```bash
browseokay nodejs --file "/path/to/skill/scripts/run.mjs" --arg query=foo --arg limit=10
```

When a goal finishes cleanly, close out the TaskSpace in a new round:

```bash
browseokay nodejs <<'EOF'
const task = await taskSpace("inspect example");
await task.finish({ keep: [] });
EOF
```

## Essential Rules

- **Not Playwright.** Use only the Browseokay / TaskSpace / Page / FileChooser / mouse / keyboard APIs from `browseokay skill`, plus `page.evaluate()` and `page.cdp()`. Do not import Playwright or launch a separate browser.
- **One goal, one TaskSpace.** Reuse the exact space name across follow-up rounds so you don't create duplicate TaskSpaces. Do not close pages marked `(user)` unless asked.
- **Respect human takeover.** If the user takes over control or an error interrupts execution, stop cleanly and do not call `task.finish()`.
- **2FA / TOTP handling.** On a 2FA verification page inside a TaskSpace, run `await ego.fillTotp()` first (or `await ego.fillTotp({ account })`). Only fall back to `await ego.getTotpCode()` if `fillTotp()` reports no visible OTP input was detected.
- **Scripts do not inherit your shell `cwd` or arbitrary workflow variables.** Always use absolute file paths and inline inputs into the script.

## Progressive Disclosure References

Read these files (paths relative to this skill directory) only when the task needs them:

| Topic | File |
|---|---|
| Workspace CLI (`read`, `ntp`, `bookmarks`, `prefs`, `control`, `record`, `import`) | `references/workspace-cli.md` |
| Active browser context, non-blocking recording, 2FA TOTP, `BROWSEOKAY_AGENT_SOCK` | `references/advanced-channel.md` |
| Record manual actions & distill reusable Skill | Skill `site-record` (`browseokay record start\|status\|stop`) |
| Auto-explore a site & generate reusable Skill | Skill `site-map` |
