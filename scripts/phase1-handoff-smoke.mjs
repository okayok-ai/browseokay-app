/**
 * Camera/mic handoff, user-owned close, and ego takeover surface.
 * Expects Browseokay AgentChannel already listening.
 */
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const helperRoot = path.join(here, "..", "helper");
const { connectAgentChannel } = await import(
  pathToFileURL(path.join(helperRoot, "agent-channel-client.mjs")).href
);
const { installEgoBindings } = await import(
  pathToFileURL(path.join(helperRoot, "ego-bindings.mjs")).href
);

const sock =
  process.env.BROWSEOKAY_AGENT_SOCK ||
  path.join(os.homedir(), "Library", "Application Support", "Browseokay", "agent.sock");
const outDir = process.env.BROWSEOKAY_SMOKE_OUT || "/tmp/browseokay-handoff-smoke";
fs.mkdirSync(outDir, { recursive: true });

const results = [];
const ok = (name, detail) => {
  results.push({ name, ok: true, detail });
  console.log("PASS", name, typeof detail === "string" ? detail : JSON.stringify(detail).slice(0, 500));
};
const fail = (name, err) => {
  const detail = err instanceof Error ? err.message : String(err);
  results.push({ name, ok: false, detail });
  console.error("FAIL", name, detail);
};

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

function cdp(client, spaceId) {
  let next = 1;
  const waiters = new Map();
  const events = [];
  const onCdp = (raw) => {
    let msg;
    try {
      msg = JSON.parse(raw);
    } catch {
      return;
    }
    if (msg.id != null && waiters.has(msg.id)) {
      waiters.get(msg.id)(msg);
      waiters.delete(msg.id);
      return;
    }
    events.push(msg);
  };
  client.on("cdp", onCdp);
  function send(method, params = {}, sessionId) {
    const id = next++;
    const payload = { id, method, params };
    if (sessionId) payload.sessionId = sessionId;
    const pending = new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        waiters.delete(id);
        reject(new Error(`timeout ${method}`));
      }, 20000);
      waiters.set(id, (msg) => {
        clearTimeout(timer);
        if (msg.error) reject(new Error(`${method} ${JSON.stringify(msg.error)}`));
        else resolve(msg.result ?? {});
      });
    });
    client.sendCdp(JSON.stringify(payload), spaceId);
    return pending;
  }
  return {
    send,
    events,
    dispose() {
      client.off("cdp", onCdp);
    },
  };
}

async function attachPage(session) {
  const listed = await session.send("Target.getTargets");
  const page = (listed.targetInfos || []).find((t) => t.type === "page") ||
    (listed.targetInfos || [])[0];
  if (!page) throw new Error(`no target ${JSON.stringify(listed).slice(0, 200)}`);
  const attached = await session.send("Target.attachToTarget", {
    targetId: page.targetId,
    flatten: true,
  });
  return attached.sessionId;
}

async function waitEvent(events, method, ms = 15000) {
  const start = Date.now();
  while (Date.now() - start < ms) {
    const found = events.find((e) => e.method === method);
    if (found) return found;
    await sleep(100);
  }
  return null;
}

function spacesOf(listed) {
  if (Array.isArray(listed)) return listed;
  if (listed && Array.isArray(listed.taskSpaces)) return listed.taskSpaces;
  return [];
}

function stateTextOf(state) {
  return typeof state === "string" ? state : JSON.stringify(state);
}

/** Real click below the 36px control bar so the renderer sees a user gesture. */
async function clickMedia(session, sessionId, origin, kind) {
  session.events.length = 0;
  await session.send("Page.navigate", { url: origin }, sessionId);
  await waitEvent(session.events, "Page.loadEventFired", 20000);
  const constraints = kind === "camera" ? "{video:true}" : "{audio:true}";
  await session.send(
    "Runtime.evaluate",
    {
      expression:
        `document.title='bo-${kind}';` +
        `document.body.insertAdjacentHTML('afterbegin','<button id="g" style="position:fixed;left:8px;top:80px;width:160px;height:48px;z-index:99999">${kind}</button>');` +
        `document.getElementById('g').onclick=()=>{navigator.mediaDevices.getUserMedia(${constraints}).catch(()=>{})}; 'ok'`,
      returnByValue: true,
    },
    sessionId,
  );
  await session.send(
    "Input.dispatchMouseEvent",
    { type: "mousePressed", x: 40, y: 100, button: "left", clickCount: 1 },
    sessionId,
  );
  await session.send(
    "Input.dispatchMouseEvent",
    { type: "mouseReleased", x: 40, y: 100, button: "left", clickCount: 1 },
    sessionId,
  );
  await sleep(1500);
}

function runOsascript(source) {
  return execFileSync("osascript", ["-e", source], { encoding: "utf8" }).trim();
}

/** Menu bar item titles, then the File menu item names. */
function readFileMenu() {
  const script = `
tell application "Browseokay" to activate
delay 0.4
tell application "System Events"
  tell process "Browseokay"
    set frontmost to true
    set barNames to name of every menu bar item of menu bar 1
    set fileItem to menu bar item 3 of menu bar 1
    click fileItem
    delay 0.4
    set names to name of every menu item of menu 1 of fileItem
    key code 53
    return (barNames as string) & " || " & (names as string)
  end tell
end tell
`;
  return runOsascript(script);
}

function clickMenuItem(title) {
  const script = `
tell application "Browseokay" to activate
delay 0.3
tell application "System Events"
  tell process "Browseokay"
    set frontmost to true
    click menu bar item 3 of menu bar 1
    delay 0.3
    click menu item ${JSON.stringify(title)} of menu 1 of menu bar item 3 of menu bar 1
  end tell
end tell
`;
  runOsascript(script);
}

function closeFrontWindow() {
  const script = `
tell application "System Events"
  tell process "Browseokay"
    if (count of windows) is 0 then error "no window"
    click (first button of window 1 whose subrole is "AXCloseButton")
  end tell
end tell
`;
  runOsascript(script);
}

function axWindow(fragment) {
  const script = `
tell application "System Events"
  tell process "Browseokay"
    set matched to windows whose name contains ${JSON.stringify(fragment)}
    if (count of matched) is 0 then return "NOWINDOW"
    set w to item 1 of matched
    set texts to {}
    try
      set texts to name of every static text of entire contents of w
    end try
    set buttons to {}
    try
      set buttons to name of every button of entire contents of w
    end try
    return (name of w as string) & " || text=" & (texts as string) & " || buttons=" & (buttons as string)
  end tell
end tell
`;
  try {
    return runOsascript(script);
  } catch (err) {
    return err instanceof Error ? err.message : String(err);
  }
}

function captureWindow(fragment, fileName) {
  const dest = path.join(outDir, fileName);
  const swift = `
import CoreGraphics
import Foundation
let frag = ProcessInfo.processInfo.environment["FRAG"] ?? ""
let info = CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as! [[String: Any]]
for w in info {
  let owner = w[kCGWindowOwnerName as String] as? String ?? ""
  let name = w[kCGWindowName as String] as? String ?? ""
  let layer = w[kCGWindowLayer as String] as? Int ?? -1
  if owner == "Browseokay" && layer == 0 && name.contains(frag) {
    print(w[kCGWindowNumber as String] as? Int ?? 0)
    exit(0)
  }
}
print("")
`;
  try {
    const id = execFileSync("swift", ["-e", swift], {
      encoding: "utf8",
      env: { ...process.env, FRAG: fragment },
    }).trim();
    if (!id || id === "0") return { dest, id: "", error: "window id not found" };
    execFileSync("screencapture", ["-l", id, "-o", "-x", dest]);
    return { dest, id };
  } catch (err) {
    return { dest, id: "", error: err instanceof Error ? err.message : String(err) };
  }
}

const client = await connectAgentChannel(sock);
const { ego, dispose } = installEgoBindings(client);
const stamp = Date.now();

try {
  let menuDump = "";
  try {
    menuDump = readFileMenu();
    if (menuDump.includes("新建空间")) ok("new-space-menu-zh", menuDump);
    else fail("new-space-menu-zh", new Error(menuDump));
  } catch (err) {
    fail("new-space-menu-zh", err);
  }

  const before = spacesOf(await ego.listTaskSpaces());
  const beforeIds = new Set(before.map((s) => s.id));
  try {
    clickMenuItem("新建空间");
    await sleep(800);
    const after = spacesOf(await ego.listTaskSpaces());
    const created = after.find((s) => !beforeIds.has(s.id) && s.createdBy === "user");
    if (!created) {
      fail("new-space-creates-user", new Error(JSON.stringify(after)));
    } else {
      ok("new-space-creates-user", created);
      await sleep(400);
      // New Space activates its window. User-owned spaces reject CDP.
      closeFrontWindow();
      await sleep(800);
      const left = spacesOf(await ego.listTaskSpaces());
      if (left.some((s) => s.id === created.id)) {
        fail("user-close-removes-space", new Error(JSON.stringify(left)));
      } else {
        ok("user-close-removes-space", { id: created.id, remaining: left.map((s) => s.id) });
      }
    }
  } catch (err) {
    fail("new-space-creates-user", err);
  }

  async function promptSpace(name, origin, kind) {
    const space = await ego.createTaskSpace(`${name}-${stamp}`);
    ego.useTaskSpace(space.id);
    const session = cdp(client, space.id);
    try {
      const sessionId = await attachPage(session);
      await session.send("Page.enable", {}, sessionId);
      await clickMedia(session, sessionId, origin, kind);
      let text = "";
      try {
        text = stateTextOf(await ego.setAgentTaskState("running"));
      } catch (err) {
        text = err instanceof Error ? err.message : String(err);
      }
      const shot = captureWindow(`bo-${kind}`, `${kind}.png`);
      const ax = axWindow(`bo-${kind}`);
      const handedOff = text.includes(kind) && text.includes("USER_IN_CONTROL");
      if (handedOff) ok(`${kind}-handoff`, { text, ax, shot });
      else fail(`${kind}-handoff`, new Error(`${text} ax=${ax} shot=${JSON.stringify(shot)}`));
      return space;
    } finally {
      session.dispose();
    }
  }

  await promptSpace("cam", "https://example.com/", "camera");
  await promptSpace("mic", "https://example.net/", "microphone");

  const overlay = await ego.createTaskSpace(`overlay-${stamp}`);
  ego.useTaskSpace(overlay.id);
  const overlayCdp = cdp(client, overlay.id);
  try {
    const sessionId = await attachPage(overlayCdp);
    await overlayCdp.send("Page.enable", {}, sessionId);
    await overlayCdp.send(
      "Runtime.evaluate",
      { expression: "document.title='bo-takeover'", returnByValue: true },
      sessionId,
    );
    const handed = await ego.handOffTaskSpace();
    await sleep(500);
    const handShot = captureWindow("bo-takeover", "handoff.png");
    const handAx = axWindow("bo-takeover");
    ok("handoff-surface", { api: handed, ax: handAx, shot: handShot });

    const taken = await ego.takeOverTaskSpace();
    await sleep(500);
    const takeShot = captureWindow("bo-takeover", "takeover.png");
    const takeAx = axWindow("bo-takeover");
    ok("takeover-surface", { api: taken, ax: takeAx, shot: takeShot });
  } catch (err) {
    fail("takeover-surface", err);
  } finally {
    overlayCdp.dispose();
  }
} catch (err) {
  fail("handoff-smoke", err);
} finally {
  try {
    dispose();
    client.close();
  } catch {
    /* already closed */
  }
}

const failed = results.filter((r) => !r.ok);
const summary = { verdict: failed.length ? "FAIL" : "PASS", failed: failed.length, results };
fs.writeFileSync(path.join(outDir, "results.json"), JSON.stringify(summary, null, 2));
console.log(JSON.stringify(summary, null, 2));
process.exit(failed.length ? 1 : 0);
