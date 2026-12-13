---
name: site-map
description: Map out a website's structure, navigation, and interactive flows in an isolated Browseokay TaskSpace, verify working selectors, and save a reusable domain-matched Skill.
whenToUse: Use whenever the user asks to explore a website, map out what a site can do, or generate a reusable browser Skill for a site without manual recording (e.g. "探索这个网站", "帮我整理这个网站的 Skill", "explore site capabilities").
---

# Explore a Website & Generate a Reusable Skill

Map out a website's real capabilities in an isolated Browseokay TaskSpace and package verified, domain-matched recipes into a progressive-disclosure Skill.

## Workflow

### 1. Identify Target Site & Scope

- Check `<browser_context>` for the active tab URL/domain (or use the URL requested by the user).
- Confirm whether the site requires login; if so, note auth needs (use `task.handOff()` if the user must sign in during an interactive run).

### 2. Explore Safely in an Isolated TaskSpace

Use `browseokay nodejs` with a dedicated space such as `taskSpace("explore-<domain>")`:
1. Navigate to the site's entry URL and capture `await page.snapshot()`.
2. Map top-level navigation, search bars, filters, tabs, primary forms, and read-only views by inspecting snapshots and probing safe read-only transitions (`search`, tab switches, pagination, opening panels).
3. **Safety boundary**: Never trigger destructive or external side-effect actions during exploration (no posting, deleting, purchasing, sending messages, or modifying production settings).

### 3. Verify Key Selectors & State Transitions

For each core capability you document:
- Confirm its semantic selector (`loc=role:...`, CSS `#id` / `[data-testid=...]`, etc.) actually resolves uniquely in a live `page.snapshot()` or `page.waitForSelector()`.
- Test at least one primary read-only workflow end-to-end across rounds so selectors and waiting conditions are proven, not guessed.

### 4. Save a Progressive-Disclosure Site Skill

Name full-site capability Skills after the short site brand/domain name (e.g. `github`, `zhipin`, `bilibili`), and save under `$DSH_HOME/skills/<site-skill-name>/` by default (so Harness discovers it globally via `/` immediately; use `<workspace>/.dsh/skills/<site-skill-name>/` when project-scoped):
- **`$DSH_HOME/skills/<site-skill-name>/SKILL.md`**: concise overview (< 150 lines) with YAML frontmatter (`name`, `description`, `domains: ["<host>"]`, `permissions: ["read"]` or `["read", "write"]`, `lastVerifiedAt: "YYYY-MM-DD"`, `whenToUse`), Auth requirements, Navigation map, and Quick Workflows (plus self-healing instruction: if a `scripts/*.mjs` fast-path script breaks due to site changes, fall back to `page.snapshot()` and offer to update the Skill).
- **`$DSH_HOME/skills/<site-skill-name>/scripts/*.mjs`** (for deterministic high-frequency tasks): clean parameterized scripts runnable via `browseokay nodejs --file "<abs path>" --arg k=v` reading `globalThis.params` and calling `await task.finish({ keep: [] })`.
- **`$DSH_HOME/skills/<site-skill-name>/references/`** (only if needed): split complex multi-step sub-workflows or detailed form schemas into separate files under `references/` so `SKILL.md` stays lean.

Finish with `await task.finish({ keep: [] })` in a clean round and report the discovered capabilities, verified workflows, and saved Skill location.
