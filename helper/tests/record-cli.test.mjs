import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import net from "node:net";
import os from "node:os";
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import {
  UserRecordingSession,
  detectSignedApiRequest,
  sanitizeApiUrl,
  summarizeJsonSchema,
} from "../record-cli.mjs";

const TESTS_DIR = path.dirname(fileURLToPath(import.meta.url));
const HELPER_DIR = path.resolve(TESTS_DIR, "..");
const CLI = path.join(HELPER_DIR, "cli.mjs");

function runCli(args, { sockPath, stateDir }) {
  return new Promise((resolve, reject) => {
    const env = {
      ...process.env,
      BROWSEOKAY_AGENT_SOCK: sockPath,
      ...(stateDir ? { EGO_BROWSER_STATE_DIR: stateDir } : {}),
    };
    const child = spawn(process.execPath, [CLI, ...args], {
      cwd: HELPER_DIR,
      env,
      stdio: ["pipe", "pipe", "pipe"],
    });
    let stdout = "";
    let stderr = "";
    child.stdout.setEncoding("utf8");
    child.stderr.setEncoding("utf8");
    child.stdout.on("data", (d) => (stdout += d));
    child.stderr.on("data", (d) => (stderr += d));
    const timer = setTimeout(() => {
      child.kill("SIGKILL");
      reject(new Error(`Timed out: ${args.join(" ")}`));
    }, 10_000);
    child.on("error", (err) => {
      clearTimeout(timer);
      reject(err);
    });
    child.on("close", (code) => {
      clearTimeout(timer);
      resolve({ status: code, stdout, stderr });
    });
    child.stdin.end();
  });
}

function startMockRecorderServer(sockPath) {
  const sockets = new Set();
  const rpcCalls = [];
  const cdpCalls = [];
  const server = net.createServer((sock) => {
    sock.setEncoding("utf8");
    sockets.add(sock);
    let buf = "";
    sock.on("data", (chunk) => {
      buf += chunk;
      let nl = buf.indexOf("\n");
      while (nl !== -1) {
        const line = buf.slice(0, nl).trim();
        buf = buf.slice(nl + 1);
        if (line) {
          const msg = JSON.parse(line);
          if (typeof msg.cdp === "string") {
            const cdp = JSON.parse(msg.cdp);
            cdpCalls.push(cdp);
            let result = {};
            if (cdp.method === "Target.getTargets") {
              result = {
                targetInfos: [
                  { targetId: "t1", type: "page", url: "https://example.com/login", title: "Login" },
                ],
              };
            } else if (cdp.method === "Target.attachToTarget") {
              result = { sessionId: "cdp-s1" };
            } else if (cdp.method === "Page.getFrameTree") {
              result = { frameTree: { frame: { id: "frame-main" } } };
            } else if (cdp.method === "Page.createIsolatedWorld") {
              result = { executionContextId: 42 };
            } else if (cdp.method === "Network.getResponseBody") {
              result = {
                body: cdp.params?.requestId === "req-safe"
                  ? JSON.stringify({ items: [{ id: 1, title: "Demo" }], total: 1 })
                  : JSON.stringify({ ok: false }),
                base64Encoded: false,
              };
            }
            sock.write(
              `${JSON.stringify({
                cdp: JSON.stringify({
                  id: cdp.id,
                  result,
                  ...(cdp.sessionId ? { sessionId: cdp.sessionId } : {}),
                }),
              })}\n`,
            );
          } else if (msg.m) {
            rpcCalls.push(msg);
            if (msg.m === "beginUserRecording") {
              sock.write(`${JSON.stringify({ id: msg.id, r: { ok: true, spaceId: 12, recording: true } })}\n`);
            } else if (msg.m === "endUserRecording") {
              sock.write(`${JSON.stringify({ id: msg.id, r: { ok: true, spaceId: 12, recording: false } })}\n`);
            } else if (msg.m === "subscribeBrowserEvents") {
              sock.write(
                `${JSON.stringify({
                  id: msg.id,
                  r: {
                    ok: true,
                    subscribed: true,
                    snapshot: {
                      connected: true,
                      spaceId: 12,
                      url: "https://example.com/login",
                      title: "Login",
                      tabs: [
                        { index: 1, targetId: "t1", url: "https://example.com/login", title: "Login", active: true },
                      ],
                    },
                  },
                })}\n`,
              );
            }
          }
        }
        nl = buf.indexOf("\n");
      }
    });
    sock.on("close", () => sockets.delete(sock));
    sock.on("error", () => sockets.delete(sock));
  });

  return new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(sockPath, () => {
      resolve({
        rpcCalls,
        cdpCalls,
        pushBindingEvent(payloadObj, sessionId = "cdp-s1") {
          const cdpFrame = JSON.stringify({
            method: "Runtime.bindingCalled",
            sessionId,
            params: { name: "__browseokayRecordEvent", payload: JSON.stringify(payloadObj) },
          });
          const wire = `${JSON.stringify({ cdp: cdpFrame })}\n`;
          for (const s of sockets) s.write(wire);
        },
        pushCdpEvent(method, params, sessionId = "cdp-s1") {
          const wire = `${JSON.stringify({
            cdp: JSON.stringify({ method, params, sessionId }),
          })}\n`;
          for (const s of sockets) s.write(wire);
        },
        pushContextChanged(data) {
          const wire = `${JSON.stringify({ event: "browser.contextChanged", reason: "tab_activated", ts: Date.now(), data })}\n`;
          for (const s of sockets) s.write(wire);
        },
        close() {
          for (const s of sockets) s.destroy();
          return new Promise((res) => server.close(() => res()));
        },
      });
    });
  });
}

test("bare browseokay record prints usage without connecting to socket", async () => {
  const res = await runCli(["record"], {
    sockPath: path.join(os.tmpdir(), "nonexistent-browseokay-rec.sock"),
  });
  assert.equal(res.status, 0);
  assert.match(res.stdout, /Usage:\s+browseokay record start/);
});

test("UserRecordingSession captures, coalesces fills, redacts secrets, tracks tab switch, and stops cleanly", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-rec-unit-"));
  const sockPath = path.join(dir, "agent.sock");
  const server = await startMockRecorderServer(sockPath);
  t.after(async () => {
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const session = new UserRecordingSession({ sockPath });
  const started = await session.start();
  assert.equal(started.recording, true);
  assert.equal(started.spaceId, 12);

  // Coalesce two consecutive fills on username
  server.pushBindingEvent({
    type: "fill",
    ts: 1000,
    url: "https://example.com/login",
    title: "Login",
    value: "ali",
    target: { tag: "input", inputType: "text", name: "username", selectors: ['input[name="username"]'] },
  });
  server.pushBindingEvent({
    type: "fill",
    ts: 1100,
    url: "https://example.com/login",
    title: "Login",
    value: "alice",
    target: { tag: "input", inputType: "text", name: "username", selectors: ['input[name="username"]'] },
  });

  // Host-side defense-in-depth redaction for password
  server.pushBindingEvent({
    type: "fill",
    ts: 1200,
    url: "https://example.com/login",
    title: "Login",
    value: "should-never-leak",
    target: { tag: "input", inputType: "password", name: "password", selectors: ['input[name="password"]'] },
  });

  // Tab switch pushed from browser
  server.pushContextChanged({
    spaceId: 12,
    url: "https://example.com/dashboard",
    title: "Dashboard",
    tabs: [
      { index: 1, targetId: "t1", url: "https://example.com/login", title: "Login", active: false },
      { index: 2, targetId: "t2", url: "https://example.com/dashboard", title: "Dashboard", active: true },
    ],
  });

  await new Promise((r) => setTimeout(r, 80));

  const trace = await session.stop();
  assert.equal(trace.recording, false);
  assert.equal(trace.stepCount, 3);
  assert.equal(trace.steps[0].type, "fill");
  assert.equal(trace.steps[0].value, "alice");
  assert.equal(trace.steps[1].type, "fill");
  assert.equal(trace.steps[1].value, "[REDACTED]");
  assert.equal(trace.steps[1].sensitive, true);
  assert.equal(trace.steps[2].type, "tab_switch");
  assert.equal(trace.steps[2].url, "https://example.com/dashboard");
  assert.ok(server.rpcCalls.some((c) => c.m === "endUserRecording"));
  assert.ok(!JSON.stringify(trace).includes("should-never-leak"));
});

test("browseokay record CLI start -> status -> stop daemon lifecycle", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-rec-cli-"));
  const sockPath = path.join(dir, "agent.sock");
  const server = await startMockRecorderServer(sockPath);
  t.after(async () => {
    await runCli(["record", "stop"], { sockPath, stateDir: dir }).catch(() => {});
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const startRes = await runCli(["record", "start"], { sockPath, stateDir: dir });
  assert.equal(startRes.status, 0, startRes.stderr);
  const started = JSON.parse(startRes.stdout);
  assert.equal(started.recording, true);
  assert.equal(started.spaceId, 12);

  server.pushBindingEvent({
    type: "click",
    ts: 2000,
    url: "https://example.com/login",
    title: "Login",
    target: { tag: "button", role: "button", text: "Sign In", selectors: ['loc=role:button[name="Sign In"]'] },
  });
  await new Promise((r) => setTimeout(r, 60));

  const statusRes = await runCli(["record", "status"], { sockPath, stateDir: dir });
  assert.equal(statusRes.status, 0);
  const status = JSON.parse(statusRes.stdout);
  assert.equal(status.active, true);
  assert.equal(status.stepCount, 1);

  const stopRes = await runCli(["record", "stop"], { sockPath, stateDir: dir });
  assert.equal(stopRes.status, 0);
  const stopped = JSON.parse(stopRes.stdout);
  assert.equal(stopped.recording, false);
  assert.equal(stopped.stepCount, 1);
  assert.equal(stopped.steps[0].type, "click");
  assert.equal(stopped.steps[0].target.text, "Sign In");
});

test("passive API sniffing summarizes unsigned GET JSON, redacts secrets, and flags signed endpoints", async (t) => {
  assert.equal(
    detectSignedApiRequest({ url: "https://example.com/api/list", headers: { "x-s": "abc" } }).signed,
    true,
  );
  assert.equal(
    detectSignedApiRequest({ url: "https://example.com/api/list?q=hi", headers: { accept: "application/json" } }).signed,
    false,
  );
  const sanitized = sanitizeApiUrl("https://example.com/api/items?q=hello&token=supersecret");
  assert.equal(sanitized.urlTemplate, "https://example.com/api/items?q=hello&token=[REDACTED]");
  assert.deepEqual(summarizeJsonSchema({ items: [{ id: 1, title: "x" }], count: 2 }), {
    items: [{ id: "number", title: "string" }],
    count: "number",
  });

  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-rec-api-"));
  const sockPath = path.join(dir, "agent.sock");
  const server = await startMockRecorderServer(sockPath);
  const session = new UserRecordingSession({ sockPath });
  t.after(async () => {
    await session.stop().catch(() => {});
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  await session.start();

  // 1. Clean same-origin GET JSON request with sensitive query token
  server.pushCdpEvent("Network.requestWillBeSent", {
    requestId: "req-safe",
    type: "Fetch",
    documentURL: "https://example.com/login",
    request: {
      url: "https://example.com/api/items?q=hello&token=leakme",
      method: "GET",
      headers: { Authorization: "Bearer never-store", Accept: "application/json" },
    },
  });
  server.pushCdpEvent("Network.responseReceived", {
    requestId: "req-safe",
    response: { status: 200, mimeType: "application/json", headers: { "content-type": "application/json" } },
  });
  server.pushCdpEvent("Network.loadingFinished", { requestId: "req-safe" });

  // 2. Signed endpoint (must be marked ui_only)
  server.pushCdpEvent("Network.requestWillBeSent", {
    requestId: "req-signed",
    type: "XHR",
    documentURL: "https://example.com/login",
    request: {
      url: "https://example.com/api/feed",
      method: "GET",
      headers: { "x-s": "anti-bot-sig", Cookie: "sid=secret" },
    },
  });
  server.pushCdpEvent("Network.responseReceived", {
    requestId: "req-signed",
    response: { status: 200, mimeType: "application/json", headers: {} },
  });
  server.pushCdpEvent("Network.loadingFinished", { requestId: "req-signed" });

  // 3. Cross-origin tracker request (must be ignored)
  server.pushCdpEvent("Network.requestWillBeSent", {
    requestId: "req-ga",
    type: "Fetch",
    documentURL: "https://example.com/login",
    request: { url: "https://www.google-analytics.com/g/collect", method: "POST", headers: {} },
  });
  server.pushCdpEvent("Network.responseReceived", {
    requestId: "req-ga",
    response: { status: 200, mimeType: "application/json", headers: {} },
  });

  await new Promise((r) => setTimeout(r, 120));
  const trace = await session.stop();
  assert.equal(trace.apiCount, 2);
  const rawTrace = JSON.stringify(trace);
  assert.ok(!rawTrace.includes("leakme"));
  assert.ok(!rawTrace.includes("never-store"));
  assert.ok(!rawTrace.includes("anti-bot-sig"));
  assert.ok(!rawTrace.includes("google-analytics.com"));

  const safeApi = trace.apiCalls.find((c) => c.pathname === "/api/items");
  assert.equal(safeApi.signed, false);
  assert.equal(safeApi.replayHint, "safe_read_api");
  assert.deepEqual(safeApi.responseSchema, { items: [{ id: "number", title: "string" }], total: "number" });

  const signedApi = trace.apiCalls.find((c) => c.pathname === "/api/feed");
  assert.equal(signedApi.signed, true);
  assert.equal(signedApi.replayHint, "ui_only");
});
