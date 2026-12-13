import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import net from "node:net";
import os from "node:os";
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import { connectAgentChannel } from "../agent-channel-client.mjs";
import { installEgoBindings } from "../ego-bindings.mjs";
import { readActiveTab } from "../read-tab.mjs";

const TESTS_DIR = path.dirname(fileURLToPath(import.meta.url));
const HELPER_DIR = path.resolve(TESTS_DIR, "..");
const CLI = path.join(HELPER_DIR, "cli.mjs");

function runCli(args, envExtra = {}) {
  return new Promise((resolve, reject) => {
    const child = spawn(process.execPath, [CLI, ...args], {
      cwd: HELPER_DIR,
      env: { ...process.env, ...envExtra },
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
    child.on("error", reject);
    child.on("close", (code) => {
      clearTimeout(timer);
      resolve({ status: code, stdout, stderr });
    });
    child.stdin.end();
  });
}

function startMockChannelServer() {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bok-read-"));
  const sockPath = path.join(dir, "agent.sock");
  const calls = [];
  let activeUrl = "https://example.com/article";
  let activeTitle = "Example Article";

  const server = net.createServer((socket) => {
    let buf = "";
    socket.setEncoding("utf8");
    socket.on("data", (chunk) => {
      buf += chunk;
      let nl = buf.indexOf("\n");
      while (nl !== -1) {
        const line = buf.slice(0, nl).trim();
        buf = buf.slice(nl + 1);
        if (line) {
          const msg = JSON.parse(line);
          if (msg.m) {
            calls.push({ type: "rpc", m: msg.m, space: msg.space });
            if (msg.m === "getActiveBrowserContext") {
              socket.write(
                JSON.stringify({
                  id: msg.id,
                  r: {
                    connected: true,
                    spaceId: 56,
                    spaceName: "Space 23",
                    ownership: "user",
                    url: activeUrl,
                    title: activeTitle,
                    tabs: [
                      {
                        index: 0,
                        active: true,
                        targetId: "TAB_READ_1",
                        url: activeUrl,
                        title: activeTitle,
                      },
                    ],
                  },
                }) + "\n",
              );
            } else if (msg.m === "beginUserRecording") {
              socket.write(
                JSON.stringify({ id: msg.id, r: { recording: true, spaceId: 56 } }) + "\n",
              );
            } else if (msg.m === "endUserRecording") {
              socket.write(
                JSON.stringify({ id: msg.id, r: { recording: false, spaceId: 56 } }) + "\n",
              );
            } else {
              socket.write(JSON.stringify({ id: msg.id, r: { ok: true } }) + "\n");
            }
          } else if (msg.cdp) {
            const cmd = JSON.parse(msg.cdp);
            calls.push({ type: "cdp", method: cmd.method, sessionId: cmd.sessionId, space: msg.space });
            if (cmd.method === "Target.attachToTarget") {
              socket.write(
                JSON.stringify({
                  cdp: JSON.stringify({ id: cmd.id, result: { sessionId: "CDP_SESS_1" } }),
                }) + "\n",
              );
            } else if (cmd.method === "Runtime.evaluate") {
              socket.write(
                JSON.stringify({
                  cdp: JSON.stringify({
                    id: cmd.id,
                    result: {
                      result: {
                        type: "object",
                        value: {
                          ok: true,
                          url: activeUrl,
                          title: activeTitle,
                          headings: [{ level: "h1", text: "Hello Read" }],
                          text: "Article body text",
                          truncated: false,
                          charCount: 17,
                          links: [{ text: "Docs", href: "https://example.com/docs" }],
                          tables: [],
                        },
                      },
                    },
                  }),
                }) + "\n",
              );
            } else if (cmd.method === "Target.detachFromTarget") {
              socket.write(
                JSON.stringify({
                  cdp: JSON.stringify({ id: cmd.id, result: {} }),
                }) + "\n",
              );
            }
          }
        }
        nl = buf.indexOf("\n");
      }
    });
  });

  return new Promise((resolve) => {
    server.listen(sockPath, () => {
      resolve({
        sockPath,
        calls,
        setActive(url, title) {
          activeUrl = url;
          activeTitle = title;
        },
        close() {
          server.close();
          fs.rmSync(dir, { recursive: true, force: true });
        },
      });
    });
  });
}

test("browseokay read --help prints usage without connecting to socket", async () => {
  const res = await runCli(["read", "--help"], {
    BROWSEOKAY_AGENT_SOCK: "/nonexistent/browseokay-agent.sock",
  });
  assert.equal(res.status, 0);
  assert.match(res.stdout, /browseokay read \[options\]/);
  assert.match(res.stdout, /--selector/);
});

test("readActiveTab and ego.readActiveTab read web tabs non-invasively and reject chrome:// URLs", async () => {
  const srv = await startMockChannelServer();
  try {
    const client = await connectAgentChannel(srv.sockPath);
    const bindings = installEgoBindings(client);
    try {
      const res = await globalThis.ego.readActiveTab();
      assert.equal(res.ok, true);
      assert.equal(res.spaceId, 56);
      assert.equal(res.targetId, "TAB_READ_1");
      assert.equal(res.title, "Example Article");
      assert.equal(res.text, "Article body text");

      assert.deepEqual(
        srv.calls.map((c) => c.m || c.method),
        [
          "getActiveBrowserContext",
          "beginUserRecording",
          "Target.attachToTarget",
          "Runtime.evaluate",
          "Target.detachFromTarget",
          "endUserRecording",
        ],
      );

      srv.setActive("chrome://new-tab-page/", "New Tab");
      const blocked = await readActiveTab(client);
      assert.equal(blocked.ok, false);
      assert.equal(blocked.error, "non_web_page");
    } finally {
      bindings.dispose();
      client.close();
    }

    const cliRes = await runCli(["read", "--max-chars", "2000"], {
      BROWSEOKAY_AGENT_SOCK: srv.sockPath,
    });
    // Reset to chrome:// was kept above so set back before CLI check:
    assert.equal(cliRes.status, 1);
    srv.setActive("https://example.com/post", "Post");
    const cliOk = await runCli(["read", "--json"], {
      BROWSEOKAY_AGENT_SOCK: srv.sockPath,
    });
    assert.equal(cliOk.status, 0);
    const parsed = JSON.parse(cliOk.stdout);
    assert.equal(parsed.ok, true);
    assert.equal(parsed.url, "https://example.com/post");
  } finally {
    srv.close();
  }
});

test("browseokay nodejs --file runs script with merged --params and --arg values", async () => {
  const srv = await startMockChannelServer();
  const workDir = fs.mkdtempSync(path.join(os.tmpdir(), "bok-file-cli-"));
  const stubSdk = path.join(workDir, "stub-sdk.mjs");
  const scriptFile = path.join(workDir, "fast.mjs");

  fs.writeFileSync(
    stubSdk,
    "export function installEgoSdk() {}\nexport async function finalizeAndFlushOutput() {}\nexport async function disposeEgoSdk() {}\n",
    "utf8",
  );
  fs.writeFileSync(
    scriptFile,
    "console.log(JSON.stringify({ params, sameRef: params === args, version: typeof ego.readActiveTab }));\n",
    "utf8",
  );

  try {
    const res = await runCli(
      [
        "nodejs",
        "--sdk-path",
        stubSdk,
        "--file",
        scriptFile,
        "--params",
        '{"limit":5,"section":"ask"}',
        "--arg",
        "section=show",
        "--arg",
        "q=a=b",
      ],
      {
        BROWSEOKAY_AGENT_SOCK: srv.sockPath,
        EGO_BROWSER_STATE_DIR: path.join(workDir, "state"),
      },
    );
    assert.equal(res.status, 0, res.stderr);
    const out = JSON.parse(res.stdout.trim());
    assert.deepEqual(out, {
      params: { limit: 5, section: "show", q: "a=b" },
      sameRef: true,
      version: "function",
    });

    const conflict = await runCli([
      "nodejs",
      "--sdk-path",
      stubSdk,
      "-e",
      "console.log(1)",
      "-f",
      scriptFile,
    ]);
    assert.equal(conflict.status, 2);
    assert.match(conflict.stderr, /cannot combine/);
  } finally {
    fs.rmSync(workDir, { recursive: true, force: true });
    srv.close();
  }
});
