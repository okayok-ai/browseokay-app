---
name: site-map
description: Map out a website's structure, navigation, and interactive flows in an isolated Browseokay TaskSpace, verify working selectors, and save a reusable domain-matched Skill.
whenToUse: Use whenever the user asks to explore a website, map out what a site can do, or generate a reusable browser Skill for a site without manual recording (e.g. "探索这个网站", "帮我整理这个网站的 Skill", "explore site capabilities").
---

# Explore a Website & Generate a Reusable Skill

Map out a website's real capabilities in an isolated Browseokay TaskSpace and package verified, domain-matched recipes into a progressive-disclosure Skill.

## Workflow

### 1. Identify Target Site, Subdomain & Auth Reality

- Check `<browser_context>` for the active tab URL/domain (or use the URL requested by the user). Distinguish marketing roots (`www.`), web apps (`chat.`, `app.`), and creator/admin consoles (`creator.`, `dash.`)—bind exact subdomains or route explicitly.
- **Inspect auth & anti-bot carefully**: shared browser cookies can mask guest login walls during exploration. Probe a visible login signal (`a[href*="login"]`, `meta[name="user-login"]`, avatar, `/login` redirect), distinguish **dismissible soft popups** (closable `×` banners) from **hard login walls / WAF**, and classify both:
  - `auth`: `"none"` (all core flows guest-friendly) | `"optional"` (public read works; personalize/write needs login) | `"required"` (core search/workspace requires login; call `task.handOff()` during exploration if blocked by guest wall).
  - `antiBot`: `"none"` | `"strict"` (Turnstile, CAPTCHAs, sliders, signed APIs — single-tab gentle pacing, UI-only interaction, immediate `handOff()`).

### 2. Explore Safely & Audit DOM Architecture

Use `browseokay nodejs` with `taskSpace("explore-<domain>")` (pre-denying `notifications`/`geolocation` via CDP `Browser.setPermission` so browser prompts do not steal focus):
1. Navigate (`{ timeout: 22000 }`, inspecting DOM even when `readyState="interactive"` on slow media sites) and capture `await page.snapshot()`.
2. **Audit DOM specifics**: check whether core content sits inside an `iframe` (use `snapshot({ scope: "subtree", root: "@ref" })`), Shadow DOM, or `<canvas>` / `[contenteditable]` editors (use click + `keyboard.paste()` rather than `fill()`).
3. Map navigation, search inputs, filters, tabs, and read-only views; separate safe `read`/search actions from **high-risk side effects** (posting, messaging, deleting, paying — require explicit confirmation / `handOff()`).

### 3. Verify Key Selectors & State Transitions

For each core capability you document:
- Confirm its semantic selector (`loc=role:...`, CSS `#id` / `[data-testid=...]`, etc.) resolves uniquely in `page.snapshot()` or `page.waitForSelector()`.
- Test at least one primary read-only workflow end-to-end so selectors and waiting conditions are proven, not guessed.

### 4. Save a Progressive-Disclosure Site Skill

Name full-site Skills after the short brand/domain (e.g. `github`, `zhipin`) under `$DSH_HOME/skills/<site-skill-name>/` by default (or `<workspace>/.dsh/skills/<site-skill-name>/`):
- **`SKILL.md`** (< 150 lines): YAML frontmatter with `name`, `description`, `domains: [...]`, `permissions: ["read"] | ["read", "write"]`, `auth: "none" | "optional" | "required"`, `antiBot: "none" | "strict"`, `lastVerifiedAt: "YYYY-MM-DD"`, `whenToUse`; document Auth check, `[免登]`/`[需登]` capability table, interactive Space choice (current tab vs new space), and high-risk confirmation rules.
- **`scripts/*.mjs`**: support optional `--arg spaceId=<id>` (use `claimTaskSpace(spaceId)` + `task.userPage()` when passed, else `taskSpace(...)`), return structured JSON with `{ ok, gated, selectorMiss }` (self-healing contract: when `selectorMiss: true`, fall back to `page.snapshot()` and offer to update the Skill), and finish via `task.finish({ keep: [] })`.
- **`references/`**: split large sub-workflows/forms into separate files loaded only after reaching that step (e.g. post-login workflows).

Finish with `await task.finish({ keep: [] })` cleanly and report the discovered capabilities and saved Skill path.
