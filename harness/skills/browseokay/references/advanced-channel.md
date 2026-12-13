# Browseokay Advanced Channel & Recording Primitives

Inside `browseokay nodejs` scripts, global `ego` exposes low-level browser channel methods alongside TaskSpace/Page helpers.

## 1. Read Active Browser Context & Tab Content (Non-Invasive)

Read the user's current active tab text, headings, links, and tables **without** showing the takeover scrim or interrupting the user:

```js
const pageData = await ego.readActiveTab({ maxChars: 12000 });
console.log(pageData);
```

Or via CLI directly: `browseokay read [--selector <css>] [--json]`.

To inspect only the currently active Space metadata, active tab URL/title, and open tabs list:

```js
const ctx = await ego.getActiveBrowserContext();
console.log(JSON.stringify(ctx, null, 2));
```

Returns `{ connected, spaceId, spaceName, ownership, url, title, tabs: [{ index, url, title, targetId, active }] }` (for the currently focused Space, or accept `{ spaceId }` / `{ profileId }` options).

## 2. Non-Blocking User Recording Observation

> **Do NOT use `beginUserRecording` + `ego.sendCDPMessage` to read page DOM.** `ego.sendCDPMessage(jsonString)` takes a serialized JSON string, returns `undefined` (replies arrive asynchronously via `ego.onCDPMessage.addListener(...)`), and requires an explicit `Target.attachToTarget({ targetId, flatten: true })` sessionId. To read a public URL, use `taskSpace(...)` + `page.goto()` / `page.evaluate()`; to read or operate a user tab, use `await claimTaskSpace(spaceId)` + `task.userPage()`. Use `beginUserRecording` only for event-recording sensors (such as `browseokay record`).

Allow CDP attachment/observation on a user-owned Space **without** enabling the blue takeover scrim or blocking human clicks/typing:

```js
await ego.beginUserRecording(); // optional: { spaceId }
try {
  // Attach to targets / observe events via CDP
  // `ego.useTaskSpace(spaceId)` + `ego.sendCDPMessage(...)`
} finally {
  await ego.endUserRecording();
}
```

When the channel disconnects, `user_recording_` automatically resets to `false`.

## 3. 2FA / TOTP Helpers

Fill or inspect domain-matched TOTP codes stored in Browseokay's 2FA Settings. **Select or claim a TaskSpace first** (`await taskSpace(...)` or `await claimTaskSpace(...)`), then call `ego.fillTotp()` / `ego.getTotpCode()`. Both return a result object (`{ ok, filled?, error?, ... }`) rather than throwing:

```js
const task = await taskSpace("login flow");
// After reaching the 2FA verification page:
const filled = await ego.fillTotp(); // optional: { account } or "account-hint"
// Only if filled.ok === false / filled.filled !== true:
const codeResult = await ego.getTotpCode();
```

## 4. Direct `BROWSEOKAY_AGENT_SOCK` NDJSON Protocol

For plugins or external tools talking directly to Chromium over the Unix Domain Socket (`process.env.BROWSEOKAY_AGENT_SOCK`, or `\\.\pipe\browseokay-agent` / named server pipe):

- **RPC request**: `{ "id": 1, "m": "<method>", "p": [...], "space": <optionalSpaceId> }\n`
- **RPC response**: `{ "id": 1, "ok": true, "r": <result> }\n` or `{ "id": 1, "ok": false, "e": "<message>", "ec": "<error_code>" }\n`
- **Flattened CDP request**: `{ "cdp": "<json-string-cdp-command>", "space": <optionalSpaceId> }\n`
- **Flattened CDP event/reply**: `{ "cdp": "<json-string-cdp-message>" }\n`
- **Real-time browser context subscription**:
  - Subscribe RPC: `{ "id": 1, "m": "subscribeBrowserEvents", "p": [{}] }\n` → returns `{ ok: true, subscribed: true, snapshot: <activeContext> }`
  - Unsubscribe RPC: `{ "id": 2, "m": "unsubscribeBrowserEvents", "p": [] }\n` → returns `{ ok: true, subscribed: false }`
  - Push frames emitted on change:
    `{ "event": "browser.contextChanged", "reason": "space_changed" | "tab_activated" | "tab_created" | "tab_closed" | "tab_updated", "ts": <epochMs>, "data": <activeContext> }\n`
  - Inside `browseokay nodejs`, exposed via `ego.subscribeBrowserEvents()`, `ego.unsubscribeBrowserEvents()`, and `ego.onBrowserEvent(cb)`.
