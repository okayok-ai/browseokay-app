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

Run a multi-step browser script in Node.js (top-level `await` supported, ES module runtime):

```bash
browseokay nodejs <<'EOF'
const task = await taskSpace("inspect example");
const page = task.page("p1");
await page.goto("https://example.com");
console.log(await page.snapshot());
EOF
```

In PowerShell / restricted shells without heredoc, write a `.mjs` file or pass `-e '...'` (with double quotes inside JS and absolute file paths for any disk I/O).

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
| Workspace CLI (`ntp`, `bookmarks`, `prefs`, `control`, `record`, `import`) | `references/workspace-cli.md` |
| Active browser context, non-blocking recording, 2FA TOTP, `BROWSEOKAY_AGENT_SOCK` | `references/advanced-channel.md` |
| Record manual actions & distill reusable Skill | Skill `browseokay-record-skill` (`browseokay record start\|status\|stop`) |
| Auto-explore a site & generate reusable Skill | Skill `browseokay-explore-site` |
