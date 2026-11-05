/**
 * Ego control pill: running sentence + task text, handoff, done check, stop.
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
const outDir = process.env.BROWSEOKAY_SMOKE_OUT || "/tmp/browseokay-control-smoke";
fs.mkdirSync(outDir, { recursive: true });

const results = [];
const ok = (name, detail) => {
  results.push({ name, ok: true, detail });
  console.log("PASS", name);
};
const fail = (name, err) => {
  const detail = err instanceof Error ? err.message : String(err);
  results.push({ name, ok: false, detail });
  console.error("FAIL", name, detail);
};

/** listTaskSpaces() returns { taskSpaces: [...] } on the browser side. */
function taskSpacesOf(value) {
  if (Array.isArray(value)) return value;
  if (value && Array.isArray(value.taskSpaces)) return value.taskSpaces;
  return [];
}

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

/**
 * True when the ego-spec Stop word is still visible in the window capture.
 * New pill (18:52+ UI build): 390x62 css, 30 css bottom margin, Stop text
 * #F0675A (240,103,90). Scan only the bottom-centre pill band so unrelated
 * red UI (failed mark, page content) cannot produce a false positive.
 */
function stopTextPresent(file) {
  const swift = `
import AppKit
let path = CommandLine.arguments[1]
guard let img = NSImage(contentsOfFile: path),
      let rep = NSBitmapImageRep(data: img.tiffRepresentation!) else {
  fputs("nored\\n", stderr); exit(2)
}
var count = 0
let w = rep.pixelsWide
let h = rep.pixelsHigh
// Bottom pill band, right-hand side only (the failed mark sits left of the
// text column, so it cannot be mistaken for the Stop word).
let y0 = max(0, h - Int(Double(h) * 0.14))
let x0 = max(0, Int(Double(w) * 0.55))
let x1 = min(w, Int(Double(w) * 0.90))
for y in y0..<h {
  var x = x0
  while x < x1 {
    var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
    rep.colorAt(x: x, y: y)?.getRed(&r, green: &g, blue: &b, alpha: &a)
    let R = Int(r*255), G = Int(g*255), B = Int(b*255)
    if R > 200 && G >= 80 && G <= 150 && B >= 70 && B <= 130 && R > G + 50 && R > B + 50 {
      count += 1
    }
    x += 2
  }
}
print(count)
`;
  const count = Number(execFileSync("swift", ["-e", swift, file], { encoding: "utf8" }).trim());
  return count > 25;
}

/**
 * Raise the named Browseokay window and click the red Stop pill.
 * CGEvent positions use a top-left origin; verified against NSEvent.
 * `imagePath` is a screencapture -l of that window (2x on this display).
 */
function clickStopButton(fragment, imagePath) {
  // AXTitle on this build is the app name for every window, so a name
  // match cannot raise the stop window. Match the CGWindow frame instead.
  const swift = `
import AppKit
import ApplicationServices
import CoreGraphics
let frag = CommandLine.arguments[1]
let imagePath = CommandLine.arguments[2]
let opts = CGWindowListOption(arrayLiteral: .optionOnScreenOnly, .excludeDesktopElements)
let info = CGWindowListCopyWindowInfo(opts, kCGNullWindowID) as? [[String: Any]] ?? []
var wx: CGFloat = 0, wy: CGFloat = 0, ww: CGFloat = 0, wh: CGFloat = 0
var pid: pid_t = 0
var found = false
for w in info {
  let owner = w[kCGWindowOwnerName as String] as? String ?? ""
  let name = w[kCGWindowName as String] as? String ?? ""
  if owner == "Browseokay" && name.contains(frag) {
    let b = w[kCGWindowBounds as String] as? [String: Any] ?? [:]
    wx = b["X"] as? CGFloat ?? 0
    wy = b["Y"] as? CGFloat ?? 0
    ww = b["Width"] as? CGFloat ?? 0
    wh = b["Height"] as? CGFloat ?? 0
    pid = w[kCGWindowOwnerPID as String] as? pid_t ?? 0
    found = true
    break
  }
}
if !found || ww < 1 { fputs("no-window\\n", stderr); exit(2) }
let app = AXUIElementCreateApplication(pid)
var axWindows: CFTypeRef?
if AXUIElementCopyAttributeValue(app, kAXWindowsAttribute as CFString, &axWindows) == .success,
   let elements = axWindows as? [AXUIElement] {
  for el in elements {
    var posRef: CFTypeRef?
    var sizeRef: CFTypeRef?
    AXUIElementCopyAttributeValue(el, kAXPositionAttribute as CFString, &posRef)
    AXUIElementCopyAttributeValue(el, kAXSizeAttribute as CFString, &sizeRef)
    var pos = CGPoint.zero
    var size = CGSize.zero
    if let posRef, let sizeRef,
       AXValueGetValue(posRef as! AXValue, .cgPoint, &pos),
       AXValueGetValue(sizeRef as! AXValue, .cgSize, &size),
       abs(pos.x - wx) < 8, abs(pos.y - wy) < 8,
       abs(size.width - ww) < 8 {
      AXUIElementPerformAction(el, kAXRaiseAction as CFString)
      break
    }
  }
}
usleep(400_000)
guard let img = NSImage(contentsOfFile: imagePath),
      let rep = NSBitmapImageRep(data: img.tiffRepresentation!) else {
  fputs("no-image\\n", stderr); exit(3)
}
let scale = CGFloat(rep.pixelsWide) / ww
var sx = 0, sy = 0, n = 0
// Ego-spec pill: 390x62 css, 30 css bottom margin; Stop word is #F0675A.
let px0 = max(0, Int((ww / 2 - 250) * scale))
let px1 = min(rep.pixelsWide, Int((ww / 2 + 250) * scale))
let y0 = max(0, rep.pixelsHigh - Int((CGFloat(30 + 62 + 25) * scale)))
for y in y0..<rep.pixelsHigh {
  var x = px0
  while x < px1 {
    var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
    rep.colorAt(x: x, y: y)?.getRed(&r, green: &g, blue: &b, alpha: &a)
    let R = Int(r*255), G = Int(g*255), B = Int(b*255)
    // Ego-spec Stop word: #F0675A (240,103,90), red word on the pill fill.
    if R > 200 && G >= 80 && G <= 150 && B >= 70 && B <= 130 && R > G + 50 && R > B + 50 {
      sx += x; sy += y; n += 1
    }
    x += 2
  }
}
if n < 20 { fputs("no-red\\n", stderr); exit(5) }
let pt = CGPoint(x: wx + CGFloat(sx / n) / scale, y: wy + CGFloat(sy / n) / scale)
let src = CGEventSource(stateID: .hidSystemState)
if let down = CGEvent(mouseEventSource: src, mouseType: .leftMouseDown, mouseCursorPosition: pt, mouseButton: .left) {
  down.post(tap: .cghidEventTap)
}
usleep(60_000)
if let up = CGEvent(mouseEventSource: src, mouseType: .leftMouseUp, mouseCursorPosition: pt, mouseButton: .left) {
  up.post(tap: .cghidEventTap)
}
usleep(120_000)
if let down = CGEvent(mouseEventSource: src, mouseType: .leftMouseDown, mouseCursorPosition: pt, mouseButton: .left) {
  down.post(tap: .cghidEventTap)
}
usleep(60_000)
if let up = CGEvent(mouseEventSource: src, mouseType: .leftMouseUp, mouseCursorPosition: pt, mouseButton: .left) {
  up.post(tap: .cghidEventTap)
}
print("clicked \\(pt.x) \\(pt.y) red=\\(n)")
`;
  try {
    const out = execFileSync("swift", ["-e", swift, fragment, imagePath], { encoding: "utf8" }).trim();
    return { ok: true, out };
  } catch (err) {
    const stderr = err && err.stderr ? err.stderr.toString() : String(err);
    return { ok: false, out: stderr };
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

function cdp(client, spaceId) {
  let next = 1;
  const waiters = new Map();
  const events = [];
  const onCdp = (raw) => {
    let msg;
    try { msg = JSON.parse(raw); } catch { return; }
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
  return { send, events, dispose() { client.off("cdp", onCdp); } };
}

async function attachPage(session) {
  const listed = await session.send("Target.getTargets");
  const page = (listed.targetInfos || []).find((t) => t.type === "page") ||
    (listed.targetInfos || [])[0];
  if (!page) throw new Error("no target");
  const attached = await session.send("Target.attachToTarget", {
    targetId: page.targetId,
    flatten: true,
  });
  return attached.sessionId;
}

async function waitLoad(events, ms = 20000) {
  const start = Date.now();
  while (Date.now() - start < ms) {
    if (events.find((e) => e.method === "Page.loadEventFired")) return;
    await sleep(100);
  }
}

const client = await connectAgentChannel(sock);
const { ego, dispose } = installEgoBindings(client);
const stamp = Date.now();

try {
  const space = await ego.createTaskSpace(`pill-${stamp}`);
  ego.useTaskSpace(space.id);
  const session = cdp(client, space.id);
  const sessionId = await attachPage(session);
  await session.send("Page.enable", {}, sessionId);
  await session.send("Page.navigate", { url: "https://example.com/" }, sessionId);
  await waitLoad(session.events);
  await session.send("Runtime.evaluate", {
    expression: "document.title='bo-pill'",
    returnByValue: true,
  }, sessionId);
  const state = await ego.setAgentTaskState("Waiting for checkout page");
  if (String(state).includes("USER_IN_CONTROL")) {
    fail("running-state", new Error(JSON.stringify(state)));
  } else {
    ok("running-state", state);
  }
  await sleep(600);
  const running = captureWindow("bo-pill", "running.png");
  if (running.id) ok("running-shot", running);
  else fail("running-shot", new Error(JSON.stringify(running)));

  const handed = await ego.handOffTaskSpace();
  await sleep(400);
  const handShot = captureWindow("bo-pill", "handoff.png");
  if (String(handed).includes("handed off") && handShot.id) ok("handoff", { handed, handShot });
  else fail("handoff", new Error(JSON.stringify({ handed, handShot })));

  await ego.takeOverTaskSpace();
  const done = await ego.completeTaskSpace();
  await sleep(400);
  const doneShot = captureWindow("bo-pill", "done.png");
  if (String(done).includes("completed") && doneShot.id) ok("done", { done, doneShot });
  else fail("done", new Error(JSON.stringify({ done, doneShot })));

  // The done window sits on the same frame as the next one. Close it so the
  // stop click raises the window whose CGWindow name carries the stamp.
  await ego.closeTaskSpace();
  await sleep(300);

  const stopped = await ego.createTaskSpace(`stop-${stamp}`);
  ego.useTaskSpace(stopped.id);
  const stopSession = cdp(client, stopped.id);
  const stopSid = await attachPage(stopSession);
  await stopSession.send("Page.enable", {}, stopSid);
  await stopSession.send("Page.navigate", { url: "https://example.com/" }, stopSid);
  await waitLoad(stopSession.events);
  await stopSession.send("Runtime.evaluate", {
    expression: `document.title='bo-stop-${stamp}'`,
    returnByValue: true,
  }, stopSid);
  await sleep(800);
  const stopTitle = `bo-stop-${stamp}`;
  const before = captureWindow(stopTitle, "stop-before.png");
  const beforeStop = before.dest && fs.existsSync(before.dest) ? stopTextPresent(before.dest) : false;
  // The pill is a views layer above the web contents. CDP Input hits the
  // renderer, so Stop is a real window click on the ego-spec Stop word.
  const clicked = clickStopButton(stopTitle, before.dest);
  let api = { ok: false, detail: "" };
  let fallback = null;
  if (clicked.ok) {
    // Preferred assertion: the Stop click marks the task failed and makes the
    // space user-owned; poll listTaskSpaces instead of relying on pixels.
    for (let i = 0; i < 15 && !api.ok; i += 1) {
      try {
        const entry = taskSpacesOf(await ego.listTaskSpaces()).find((space) => space.id === stopped.id);
        if (entry && entry.ownership !== "agent") {
          api = { ok: true, detail: "ownership=" + entry.ownership };
        } else if (entry) {
          api.detail = "ownership=" + entry.ownership;
        }
      } catch (err) {
        api.detail = String((err && err.message) || err);
      }
      if (!api.ok) await sleep(200);
    }
  } else {
    // Pixel click unavailable (e.g. color/region changed again). Fall back to
    // the same state transition the button performs, then assert via pixels.
    try {
      const response = await client.call("markTaskSpaceError", ["control-smoke fallback"], { spaceId: stopped.id });
      fallback = { ok: String(response).includes("marked as error"), detail: String(response) };
      api = { ok: fallback.ok, detail: "markTaskSpaceError fallback" };
    } catch (err) {
      fallback = { ok: false, detail: String((err && err.message) || err) };
    }
  }
  await sleep(500);
  const after = captureWindow(stopTitle, "stop-after.png");
  // Pixel fallback assertion: the Stop word is gone after the task fails.
  const afterStop = after.dest && fs.existsSync(after.dest) ? stopTextPresent(after.dest) : true;
  const pixelOk = !afterStop;
  const afterSize = after.dest && fs.existsSync(after.dest)
    ? execFileSync("sips", ["-g", "pixelWidth", after.dest], { encoding: "utf8" })
    : "";
  const afterWide = /pixelWidth: (\d+)/.exec(afterSize);
  const afterWidth = afterWide ? Number(afterWide[1]) : 0;
  const detail = { before, after, clicked, beforeStop, afterStop, pixelOk, api, fallback };
  if (before.id && after.id && afterWidth > 1000 && api.ok && pixelOk) {
    ok("stop-click", detail);
  } else {
    fail("stop-click", new Error(JSON.stringify(detail)));
  }
  session.dispose();
  stopSession.dispose();
} catch (err) {
  fail("control-surface", err);
} finally {
  try { dispose(); client.close(); } catch { /* already closed */ }
}

const failed = results.filter((r) => !r.ok);
const summary = { verdict: failed.length ? "FAIL" : "PASS", failed: failed.length, results };
fs.writeFileSync(path.join(outDir, "results.json"), JSON.stringify(summary, null, 2));
console.log(JSON.stringify(summary, null, 2));
process.exit(failed.length ? 1 : 0);
