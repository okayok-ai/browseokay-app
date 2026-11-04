/**
 * Phase 1 kernel smoke: per-Space downloads, JS dialog replay, permission reason.
 * Expects Browseokay AgentChannel already listening.
 */
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { pathToFileURL, fileURLToPath } from "node:url";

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
const outDir = process.env.BROWSEOKAY_SMOKE_OUT || "/tmp/browseokay-kernel-smoke";
fs.mkdirSync(outDir, { recursive: true });

const results = [];
const ok = (name, detail) => {
  results.push({ name, ok: true, detail });
  console.log("PASS", name, typeof detail === "string" ? detail : JSON.stringify(detail).slice(0, 400));
};
const fail = (name, err) => {
  const detail = err instanceof Error ? err.message : String(err);
  results.push({ name, ok: false, detail });
  console.error("FAIL", name, detail);
};

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

/** One CDP session against the selected Space. */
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

async function waitEvent(events, method, ms = 8000) {
  const start = Date.now();
  while (Date.now() - start < ms) {
    const found = events.find((e) => e.method === method);
    if (found) return found;
    await sleep(100);
  }
  return null;
}

function filesIn(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir).filter((name) => !name.endsWith(".crdownload"));
}

async function downloadInto(ego, client, spaceId, dir, marker) {
  ego.useTaskSpace(spaceId);
  const session = cdp(client, spaceId);
  try {
    const sessionId = await attachPage(session);
    await session.send("Page.enable", {}, sessionId);
    await session.send(
      "Page.setDownloadBehavior",
      { behavior: "allowAndName", downloadPath: dir },
      sessionId,
    );
    await session.send(
      "Runtime.evaluate",
      {
        expression: `(function(){
          const a=document.createElement('a');
          a.href=URL.createObjectURL(new Blob(['${marker}'],{type:'text/plain'}));
          a.download='note.txt';
          (document.body||document.documentElement).appendChild(a);
          a.click();
          return 'clicked';
        })()`,
        userGesture: true,
      },
      sessionId,
    );
    for (let i = 0; i < 40; i++) {
      const names = filesIn(dir);
      for (const name of names) {
        const full = path.join(dir, name);
        const text = fs.readFileSync(full, "utf8");
        if (text.includes(marker)) return { name, text };
      }
      await sleep(250);
    }
    return null;
  } finally {
    session.dispose();
  }
}

const client = await connectAgentChannel(sock);
const { ego, dispose } = installEgoBindings(client);
const stamp = Date.now();
const dirA = path.join(outDir, `space-a-${stamp}`);
const dirB = path.join(outDir, `space-b-${stamp}`);
fs.mkdirSync(dirA, { recursive: true });
fs.mkdirSync(dirB, { recursive: true });

try {
  const spaceA = await ego.createTaskSpace(`kernel-a-${stamp}`);
  const spaceB = await ego.createTaskSpace(`kernel-b-${stamp}`);
  ok("create-two-spaces", { a: spaceA.id, b: spaceB.id });

  const gotA = await downloadInto(ego, client, spaceA.id, dirA, "hello-a");
  const gotB = await downloadInto(ego, client, spaceB.id, dirB, "hello-b");
  if (gotA && gotB && filesIn(dirA).length && filesIn(dirB).length) {
    const leaked = filesIn(dirA).some((n) => fs.readFileSync(path.join(dirA, n), "utf8").includes("hello-b"));
    if (leaked) fail("download-isolation", new Error("space B file landed in space A"));
    else ok("download-isolation", { a: gotA.name, b: gotB.name });
  } else {
    fail("download-isolation", new Error(`a=${JSON.stringify(gotA)} b=${JSON.stringify(gotB)} dirA=${filesIn(dirA)} dirB=${filesIn(dirB)}`));
  }

  ego.useTaskSpace(spaceA.id);
  const dialog = cdp(client, spaceA.id);
  const sessionId = await attachPage(dialog);
  await dialog.send("Page.enable", {}, sessionId);
  // alert() does not return until the dialog is handled. Do not await it.
  dialog
    .send(
      "Runtime.evaluate",
      { expression: "alert('stay-with-space')", userGesture: true },
      sessionId,
    )
    .catch(() => {});
  const opening = await waitEvent(dialog.events, "Page.javascriptDialogOpening");
  if (!opening) {
    fail("dialog-opened", new Error(`events=${JSON.stringify(dialog.events.map((e) => e.method))}`));
  } else {
    ok("dialog-opened", opening.params || {});
  }
  dialog.dispose();
  dispose();
  client.close();
  await sleep(400);

  const client2 = await connectAgentChannel(sock);
  const rebound = installEgoBindings(client2);
  try {
    rebound.ego.useTaskSpace(spaceA.id);
    const again = cdp(client2, spaceA.id);
    const session2 = await attachPage(again);
    again.events.length = 0;
    const enablePromise = again.send("Page.enable", {}, session2).catch((err) => err);
    const replay = await waitEvent(again.events, "Page.javascriptDialogOpening", 5000);
    if (replay) ok("dialog-replay-after-disconnect", replay.params || {});
    else fail("dialog-replay-after-disconnect", new Error(`events=${JSON.stringify(again.events.map((e) => e.method))}`));
    await again.send("Page.handleJavaScriptDialog", { accept: true }, session2);
    await sleep(300);
    try {
      const state = await rebound.ego.setAgentTaskState("running");
      ok("dialog-did-not-hand-off", state);
    } catch (err) {
      fail("dialog-did-not-hand-off", err);
    }
    again.dispose();

    rebound.ego.useTaskSpace(spaceB.id);
    const perm = cdp(client2, spaceB.id);
    const permSession = await attachPage(perm);
    await perm.send("Page.enable", {}, permSession);
    perm.events.length = 0;
    // Fresh origin: example.com may already have a geolocation decision in this profile.
    await perm.send("Page.navigate", { url: "https://example.org/" }, permSession);
    await waitEvent(perm.events, "Page.loadEventFired", 20000);
    await perm.send(
      "Runtime.evaluate",
      {
        expression:
          "document.body.insertAdjacentHTML('afterbegin','<button id=\"g\" style=\"position:fixed;left:8px;top:80px;width:120px;height:48px;z-index:99999\">geo</button>'); document.getElementById('g').onclick=()=>navigator.geolocation.getCurrentPosition(()=>{},()=>{}); 'ok'",
        returnByValue: true,
      },
      permSession,
    );
    await perm.send(
      "Input.dispatchMouseEvent",
      { type: "mousePressed", x: 40, y: 100, button: "left", clickCount: 1 },
      permSession,
    );
    await perm.send(
      "Input.dispatchMouseEvent",
      { type: "mouseReleased", x: 40, y: 100, button: "left", clickCount: 1 },
      permSession,
    );
    await sleep(1200);
    let title = "";
    try {
      const titled = await perm.send(
        "Runtime.evaluate",
        { expression: "document.title", returnByValue: true },
        permSession,
      );
      title = titled?.result?.value || "";
    } catch {
      title = "";
    }
    let stateText = "";
    try {
      const state = await rebound.ego.setAgentTaskState("running");
      stateText = typeof state === "string" ? state : JSON.stringify(state);
    } catch (err) {
      stateText = err instanceof Error ? err.message : String(err);
    }
    if (stateText.includes("location") || stateText.includes("notifications")) {
      ok("permission-reason", stateText);
    } else {
      fail(
        "permission-reason",
        new Error(`${stateText || "prompt did not hand off"} title=${title}`),
      );
    }
    perm.dispose();
  } finally {
    rebound.dispose();
    client2.close();
  }
} catch (err) {
  fail("kernel-smoke", err);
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
