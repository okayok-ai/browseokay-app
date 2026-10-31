# Overnight report — Browseokay / okayok (Mac Mini)

**Host:** LOCAL Mac Mini · `/Volumes/Data1/workspace/okayok`  
**Started:** 2026-11-01 ~00:48 CST  
**Updated:** 2026-11-01 ~05:10 CST
**Constraints:** no push · no user questions · website = separate worker  
**This machine owns:** **Mac Mini track**  
**Windows track:** runs **separately in parallel** (another worker/owner) — Mac does not block on Win; Win does not block on Mac. Sync only via Git later (still **no push tonight**).

## Phased approach (mandatory)

| Phase | Goal | Allowed | Forbidden |
|-------|------|---------|-----------|
| **Phase 1 (NOW)** | **Faithful replication** of ego lite agent-facing behavior/architecture | Correct impl matching upstream contract; comparison tests vs upstream/App; **document deviations** | Optimizations, redesigns, “better than ego” (design §7), extra abstractions, premature Browseokay-only APIs |
| **Phase 2+** | Differentiating improvements | Only after **explicit user discussion** | Starting Phase 2 overnight without approval |

**Phase 1 decisions locked:**

1. Agent tip = merged `upstream/dev` as-is (`2d1e965`); keep Okayok hygiene only.
2. Browseokay helper implements the **same** `globalThis.ego` + CLI subset agents use; no claim-confirm / true-concurrency / telemetry redesigns yet.
3. Deviations listed under **Deviations** (do not silently “fix” them).
4. “Better than upstream” → **Morning review parking lot** only.
5. Mac Mini advances Mac; Windows parallel track is independent.
6. AgentChannel starts with the browser (ego-like always-on). Design §5.2 “settings default off” parked as Phase 2 security UX — not implemented tonight.

## Status summary

| Area | State |
|------|-------|
| Phase | **1 — faithful replication** |
| Platform track | **Mac Mini** (Windows = parallel, separate) |
| Agent merge branch | `cursor/upstream-dev-merge-a273` @ `2d1e965` |
| Diff vs `upstream/dev` | **0 behind** — runtime trees identical |
| `npm test` / site-skills / App smoke | **PASS** (see earlier) |
| browseokay-app branch | `cursor/phase1-agent-helper-b032` @ **pending commit** (not pushed) |
| Helper unit tests | **PASS 6 / 0 fail** |
| H2 AgentChannel accept + BUILD.gn | **CODE WIRED** in tree + patches; `gn gen` OK |
| H2/H3/H4/M2/M3 + persist/UCT/overlay compile + chrome link | **GREEN** |
| SpaceService (H3) | **WIRED** — SessionService Space id persistence + **restart E2E PASS** |
| Snapshot (M2) | **LIVE SOCK SMOKE PASS** (data:/local fixture) |
| Mouse highlight (M3) | **chrome overlay preferred** + JS fallback; sock smoke PASS |
| UserControlTracker | **WIRED** (permission → ego reason keys; device chooser title map) |
| Website rebuild | deferred (other worker) |

## Completed

### browseokay-agent (unchanged this slice)

- Full tip parity + 618 tests + App smokes (documented previously).

### browseokay-app H2 remainder (earlier)

**Prior tip:** `ca9ea6d` `fix(agent-channel): dedicated BrowseokayAgentIO + UI hops`

**Under `chromium_files/chrome/browser/browseokay/`:**

| File | Role |
|------|------|
| `agent/agent_channel_server.{h,cc}` | UDS `BindAndListen`, uid auth, accept loop, connection list |
| `agent/agent_connection.{h,cc}` | Line JSON read/write; dispatch; CDP → `cdpErr` stub |
| `agent/ego_command_dispatcher.{h,cc}` | ego.* → SpaceService; async snapshot |
| `cdp/space_*.{h,cc}` | Space CDP client + mini Target/Browser router |
| `agent/ego_errors.h` | Stable `EGO_*` code strings |
| `space/space.{h,cc}` | One Space = one Browser window + ownership / tabs |
| `space/space_service.{h,cc}` | Global registry + M1/M2/M3 methods |
| `snapshot/snapshot_builder.{h,cc}` | **M2** APC → ego content/refs |
| `browseokay_agent_service.{h,cc}` | Process singleton Start/Stop |
| `BUILD.gn` | deps: browser_window / navigator / tab_strip / content / net / optimization_guide |

**Patches (branding patches untouched):**

- `chromium_patches/chrome/browser/BUILD.gn.patch` — `//chrome/browser/browseokay` dep
- `chromium_patches/chrome/browser/chrome_browser_main.cc.patch` — Start in `PostBrowserStart`, Stop in `PostMainMessageLoopRun`
- `.features.yaml` — `agent_channel` feature group


### Space CDP H4 (earlier)

**Files:** `cdp/space_devtools_client.{h,cc}`, `cdp/space_cdp_router.{h,cc}`.

**Sock smoke (PASS):** helper against live agent.sock — getBrowserVersion, listProfiles, createTaskSpace, listTabs, CDP Target.getTargets.

**Fix during smoke:** Accept crashed on UI → dedicated BrowseokayAgentIO; UI hops for Profile/Space/CDP.


### Snapshot M2 + mouse highlight M3 (this slice)

**M2 faithful path:**

1. `EgoCommandDispatcher::DispatchAsync("snapshot")` → `SpaceService::TakeSnapshot`.
2. `AgentConnection` awaits async result before writing `{id,r|e}` line.
3. Active tab `WebContents` → `optimization_guide::GetAIPageContent` with `ActionableAIPageContentOptions(on_critical_path=true)`.
4. `snapshot/snapshot_builder` serializes APC into ego tree text + `refs[]`:
   - roles from aria / form-control / attribute type
   - compact empty/unnamed containers (native-snapshot-ref-requirement)
   - sequential `refId` for actionable nodes; `frameId` = document token for non-main frames
   - options: `scope` (full_page / only_within_viewport / subtree), `root`, `includeActionMarks`, `interactiveOnly`, `includeStableLocator`, `maxResultLength`
   - failures → `__reject__` + `EGO_SNAPSHOT_FAILED` / `EGO_WEB_CONTENTS_UNAVAILABLE` / space errors
5. Compile: `browseokay` + `ninja chrome` (SOLINK `libchrome_dll.dylib`) **GREEN**.

**M3 lite (time-boxed):**

- `animationHighlightMouseToPosition(x,y)` wired through SpaceService.
- Injects short-lived fixed ring via `ExecuteJavaScriptInIsolatedWorld` (`ISOLATED_WORLD_ID_CHROME_INTERNAL`).
- Returns `"<id> mouse highlight shown."` (ego string shape).
- Overlay path preferred when Space chrome overlay is attached; JS ring remains fallback.

### SessionService Space id persistence + UserControl + overlay (this slice)

1. **Persistence (§5.4):** `omit_from_session_restore=false`; Space fields written via `SessionService::AddWindowExtraData` keys `browseokay.space_{id,name,created_by,ownership}`; `session_restore.cc` calls `AdoptRestoredBrowser` so ids survive restart for `claimTaskSpace`.
2. **UserControlTracker (§5.6):** observes `PermissionRequestManager` per tab; maps RequestType → ego reason keys (`notifications`, `location`, `camera`, …); device chooser hook in `chooser_bubble_ui.cc` maps title → `bluetooth|usb|serial|hid`.
3. **SpaceOverlayView:** status bar + Take over/Give back + mouse ring; `browser_view.cc` registers attach hook (avoids browseokay↔ui cycle). Overlay Label crash fixed (no non-opaque PaintToLayer under Label DCHECK).
4. **Compile:** `ninja chrome` / `libchrome_dll.dylib` **GREEN**.

### Restart Space id E2E (this slice) — **PASS**

**Fixes required for faithful restore:**

1. `AdoptRestoredBrowser` also on `ShouldRestoreToExistingBrowser()` path (first window merges into existing Browser — previously skipped CreateRestoredBrowser).
2. Adopt registers Space **without** immediate overlay attach; `RequestAttachSpaceOverlay` posted to next UI turn (sync SessionRestore + InitViews race).
3. E2E launch uses `--disable-features=EncryptSessionStorage,SessionRestoreInfobar` — default-on `EncryptSessionStorage` deadlocks/hangs sync restore before AgentChannel starts on this Mac (D19).
4. Restart after **clean** exit (`profile.exit_type=Normal` + `Local State was.restarted=true`). Post-crash launches intentionally skip auto-restore (Chromium crash-loop guard); crash bubble restore is UI-driven.

**PASS checks:**

1. createTaskSpace → completeTaskSpace → Sessions contains `browseokay.space_*`
2. Relaunch restores **same id** + name + `ownership=user`
3. `claimTaskSpace(id)` returns stable id; `listTabs` keeps about:blank + RestartE2E data: tab
4. `snapshot` after claim returns content+refs

### Live sock smoke (prior + this slice)

**Launch:** `Browseokay.app` from `out/Release` with isolated `--user-data-dir` (keep parent shell alive / nohup; SIGHUP kills bare `&`).

**PASS (local data: fixture) — core:**

1. getBrowserVersion / createTaskSpace / listTabs seed / createTab(data: LocalFixture)
2. `ego.snapshot` → content+refs
3. `setAgentTaskState` / `animationHighlightMouseToPosition` → `"1 mouse highlight shown."`
4. `handOffTaskSpace` → snapshot rejects `EGO_TASK_SPACE_USER_IN_CONTROL`; `takeOverTaskSpace` restores snapshot
5. **Restart Space id + claim + snapshot** — **PASS** (see above)

**HTTPS under proxy:** `https://example.com/` snapshot still short/empty (D16) — expected overnight; morning recheck with proxy off.

### SpaceService H3 (earlier)

**Wired methods:** `listTaskSpaces`, `createTaskSpace`, `claimTaskSpace`, `closeTaskSpace`, `completeTaskSpace`, `handOffTaskSpace`, `takeOverTaskSpace`, `setAgentTaskState`, `createTab`, `listTabs`, **`snapshot` (M2)**, **`animationHighlightMouseToPosition` (M3)**.

**Applied into** `/Volumes/Data1/workspace/okayok/chromium/src` (working tree) for compile. Socket path: `~/Library/Application Support/Browseokay/agent.sock` (dir `0700`, sock `0600`).

**Build notes:**

- `third_party/ninja/ninja` used (depot_tools wrapper needs bootstrap for `python3_bin_reldir.txt`).
- M2 compile fixes: `TrimWhitespaceASCII` → `string_view` cast; include `ai_page_content.mojom.h` for `AIPageContentOptionsPtr` complete type; APC callback via lambda (avoid incomplete forward decl in header).
- Overlay: Labels require opaque ancestor layers — SpaceOverlayView avoids PaintToLayer on root.

## Gap inventory (open-source agent)

**NONE** vs `upstream/dev`.

## Deviations (Phase 1 — document only)

| # | Deviation | Disposition |
|---|-----------|-------------|
| D1–D8 | (unchanged from earlier overnight sections) | keep |
| D9 | AgentChannel **always starts** with browser (no settings toggle) | Matches ego always-on helper; design “default off” = Phase 2 parking |
| D10 | ~~snapshot / mouse-highlight not implemented~~ → **implemented** M2 + M3 | closed |
| D12 | ~~in-memory Space ids~~ → **SessionService extra_data + restore adopt** | **closed** — restart E2E PASS (claim stable id) |
| D13 | No UI “user New Space” yet — `listTaskSpaces` only returns agent-created / completed spaces | User Space UI later; claim works on completed→user spaces |
| D11 | Full app link still on App Store Xcode 27B52 (locked ZT2T not mounted) | Morning: relink under locked toolchain if available |
| D14 | ~~JS-only highlight~~ → chrome overlay preferred; JS fallback remains if overlay not attached | Faithful API string |
| D15 | Snapshot text is APC-derived ego-like tree; not bit-identical to ego AX serializer | Phase 1 contract: content/refs shape + options; golden text parity = morning E2E |
| D16 | example.com sock smoke flaky under system proxy 127.0.0.1:7897 | Use data:/local fixtures overnight; morning recheck with proxy off |
| D17 | Browser `selected_space_id` is process-global (one dispatcher) across UDS connections | Matches ego process-level selection; connection-local = Phase 2 §7 |
| D18 | Device chooser reason uses title substring map (no RTTI/`dynamic_cast` in Chromium) | Faithful ego keys; brittle if chooser copy changes |
| D19 | Overnight restart E2E needs `--disable-features=EncryptSessionStorage` | Default-on encrypt path hangs sync SessionRestore before AgentChannel on this host; morning: root-cause OSCrypt/async vs disable permanently for Browseokay |

## Task breakdown (Mac)

| ID | Task | Status |
|----|------|--------|
| A0–A6 | Agent tip verify + tests + App smoke | **done** |
| H1 | Helper façade + fake tests | **done** |
| H2a | AgentChannel accept loop + JSON connection | **done** (code) |
| H2b | BUILD.gn + browser_main wire + features.yaml | **done** |
| H2c | Compile `browseokay` target green | **done** |
| H3 | SpaceService + createTab/listTabs parity | **done** (faithful; compile green) |
| H4 | Space CDP router | **done** (faithful; compile green) |
| M2 | Snapshot builder + async wire | **done** + **live sock smoke PASS** |
| M3 | Mouse highlight + chrome overlay | **done** + **live sock smoke PASS** |
| M2b | createTaskSpace blank-tab seed | **done** (`683ccb5`) |
| P1 | SessionService Space id persistence | **done** + **restart E2E PASS** |
| P1 | UserControlTracker + device chooser hook | **done** |
| P1 | Space chrome overlay (status/takeover/mouse) | **done** |
| W* | Windows | parallel owner |

## In progress

- Phase 1 Mac overnight slice complete for faithful core + restart id. Remaining: D16 https (proxy off), D15 golden text, D19 EncryptSessionStorage root-cause.


## Blocked / risks

- Full Browseokay.app link still needs locked Xcode/SDK pins ideally (`XCODE_VERSION` / ZT2T) — using `/Applications/Xcode.app` 27B52 for overnight compile.
- System proxy can stall external HTTPS loads in Browseokay (D16).
- `EncryptSessionStorage` default-on hangs sync restore here unless disabled (D19).

## Morning review

1. Re-run sock smoke on https fixture with **proxy off**; compare APC text vs ego (D15).
2. ~~Restart Space id / claimTaskSpace~~ → **PASS overnight** (reconfirm without EncryptSessionStorage disable if OSCrypt fixed).
3. Windows track continues named-pipe / paths in parallel.
4. Still **no push**.


## Parking lot (Phase 2+)

- Settings toggle default-off + toolbar indicator
- claimTaskSpace confirmation
- True multi-agent concurrency redesign
- WebMCP

## Decisions log

1. H2 wires accept loop + BUILD now; Space/CDP still stubbed with ego-shaped errors.
2. Always-on AgentChannel for Phase 1 fidelity to ego availability.
3. Branding patches left alone; only additive browseokay + browser patches.
4. No push.
5. SpaceService M1 wired after compile green; CDP/snapshot still stubbed.
6. Cr157 Value API: use DictValue/ListValue (not Value::Dict/List).
7. H4 CDP router wired; full chrome link + sock smoke PASS.
8. AgentChannel must run on IO MessagePump (dedicated BrowseokayAgentIO); UI hops for browser APIs.
9. M2 uses Actionable APC + browser-process serializer; async Dispatch for snapshot only.
10. M3 highlight prefers SpaceOverlayView; isolated-world JS fallback remains.
11. Live smoke authorized for overnight: Browseokay launched with isolated UDD; snapshot+highlight PASS on data: URL.
12. createTaskSpace seeds about:blank when strip empty (faithful non-empty listTabs).
13. Space ids persist via SessionService window extra_data + session_restore adopt hook.
14. Overlay attach uses function hook from BrowserView (no browseokay→ui cycle).
15. Device chooser reasons mapped from title text (Chromium builds without RTTI).
16. AdoptRestoredBrowser must also run when the first restored window merges into an existing Browser.
17. Defer overlay attach after adopt (PostTask) so sync SessionRestore can finish.
18. Restart E2E on this Mac: disable `EncryptSessionStorage` for sync restore; prefer clean exit + `was.restarted` (post-crash skips auto-restore).

---

*Updated continuously during overnight run.*
