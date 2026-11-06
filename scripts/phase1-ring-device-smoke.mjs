/**
 * Task-status ring + setAgentTaskState beside the takeover bar,
 * and bluetooth / usb / serial / hid chooser handoff.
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
const outDir = process.env.BROWSEOKAY_SMOKE_OUT || "/tmp/browseokay-ring-smoke";
fs.mkdirSync(outDir, { recursive: true });

const results = [];
const ok = (name, detail) => {
  results.push({ name, ok: true, detail });
  console.log("PASS", name, typeof detail === "string" ? detail : JSON.stringify(detail).slice(0, 600));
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

function stateTextOf(state) {
  return typeof state === "string" ? state : JSON.stringify(state);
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

/** Click below the two-row bar (36 + 36). */
async function clickChooser(session, sessionId, origin, kind, expression) {
  session.events.length = 0;
  await session.send("Page.navigate", { url: origin }, sessionId);
  await waitEvent(session.events, "Page.loadEventFired", 20000);
  const installed = await session.send(
    "Runtime.evaluate",
    {
      expression:
        `document.title='bo-${kind}';` +
        `document.body.insertAdjacentHTML('afterbegin','<button id="g" style="position:fixed;left:8px;top:120px;width:180px;height:48px;z-index:99999">${kind}</button>');` +
        `window.__chooser='pending';` +
        `document.getElementById('g').onclick=()=>{${expression}}; 'ok'`,
      returnByValue: true,
    },
    sessionId,
  );
  await session.send(
    "Input.dispatchMouseEvent",
    { type: "mousePressed", x: 40, y: 140, button: "left", clickCount: 1 },
    sessionId,
  );
  await session.send(
    "Input.dispatchMouseEvent",
    { type: "mouseReleased", x: 40, y: 140, button: "left", clickCount: 1 },
    sessionId,
  );
  await sleep(1800);
  let pageNote = "";
  try {
    const noted = await session.send(
      "Runtime.evaluate",
      { expression: "String(window.__chooser||'')", returnByValue: true },
      sessionId,
    );
    pageNote = noted.result?.value ?? "";
  } catch (err) {
    pageNote = err instanceof Error ? err.message : String(err);
  }
  return { installed: installed.result?.value ?? installed, pageNote };
}

const choosers = [
  {
    kind: "bluetooth",
    origin: "https://example.com/",
    expression:
      "navigator.bluetooth.requestDevice({acceptAllDevices:true}).then(()=>{window.__chooser='picked'}).catch(e=>{window.__chooser=String(e)})",
  },
  {
    kind: "usb",
    origin: "https://example.org/",
    expression:
      "navigator.usb.requestDevice({filters:[]}).then(()=>{window.__chooser='picked'}).catch(e=>{window.__chooser=String(e)})",
  },
  {
    kind: "serial",
    origin: "https://example.net/",
    expression:
      "navigator.serial.requestPort().then(()=>{window.__chooser='picked'}).catch(e=>{window.__chooser=String(e)})",
  },
  {
    kind: "hid",
    origin: "https://www.iana.org/",
    expression:
      "navigator.hid.requestDevice({filters:[]}).then(()=>{window.__chooser='picked'}).catch(e=>{window.__chooser=String(e)})",
  },
];

const client = await connectAgentChannel(sock);
const { ego, dispose } = installEgoBindings(client);
const stamp = Date.now();

try {
  const ringSpace = await ego.createTaskSpace(`ring-${stamp}`);
  ego.useTaskSpace(ringSpace.id);
  const ringCdp = cdp(client, ringSpace.id);
  try {
    const sessionId = await attachPage(ringCdp);
    await ringCdp.send("Page.enable", {}, sessionId);
    await ringCdp.send(
      "Page.navigate",
      { url: "https://example.com/" },
      sessionId,
    );
    await waitEvent(ringCdp.events, "Page.loadEventFired", 20000);
    await ringCdp.send(
      "Runtime.evaluate",
      { expression: "document.title='bo-ring'", returnByValue: true },
      sessionId,
    );
    const state = await ego.setAgentTaskState("Waiting for checkout page");
    const text = stateTextOf(state);
    if (text.includes("USER_IN_CONTROL") || text.includes("error")) {
      fail("task-state-keeps-agent", new Error(text));
    } else {
      ok("task-state-keeps-agent", text);
    }
    await sleep(700);
    const shot = captureWindow("bo-ring", "ring-task.png");
    if (shot.id) ok("ring-screenshot", shot);
    else fail("ring-screenshot", new Error(JSON.stringify(shot)));
  } catch (err) {
    fail("ring-task", err);
  } finally {
    ringCdp.dispose();
  }

  for (const item of choosers) {
    const space = await ego.createTaskSpace(`${item.kind}-${stamp}`);
    ego.useTaskSpace(space.id);
    const session = cdp(client, space.id);
    try {
      const sessionId = await attachPage(session);
      await session.send("Page.enable", {}, sessionId);
      const click = await clickChooser(
        session,
        sessionId,
        item.origin,
        item.kind,
        item.expression,
      );
      // The device chooser prompt can arrive a moment after the click; poll
      // and re-trigger once (same race as the camera/mic handoff smoke).
      let text = "";
      let handed = false;
      for (let round = 0; round < 2 && !handed; round += 1) {
        if (round > 0) {
          await sleep(500);
          try {
            await clickChooser(
              session,
              sessionId,
              item.origin,
              item.kind,
              item.expression,
            );
          } catch {
            /* second click is best effort */
          }
        }
        for (let attempt = 0; attempt < 20 && !handed; attempt += 1) {
          try {
            text = stateTextOf(await ego.setAgentTaskState("running"));
          } catch (err) {
            text = err instanceof Error ? err.message : String(err);
          }
          handed = text.includes(item.kind) && text.includes("USER_IN_CONTROL");
          if (!handed) await sleep(300);
        }
      }
      const shot = captureWindow(`bo-${item.kind}`, `${item.kind}.png`);
      if (handed) ok(`${item.kind}-handoff`, { text, click, shot });
      else fail(`${item.kind}-handoff`, new Error(`${text} click=${JSON.stringify(click)} shot=${JSON.stringify(shot)}`));
    } catch (err) {
      fail(`${item.kind}-handoff`, err);
    } finally {
      session.dispose();
    }
  }
} catch (err) {
  fail("ring-device-smoke", err);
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
