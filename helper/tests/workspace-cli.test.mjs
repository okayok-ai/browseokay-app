import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import { connectAgentChannel } from "../agent-channel-client.mjs";
import { installEgoBindings } from "../ego-bindings.mjs";
import { startFakeAgentChannelServer } from "../fake-agent-channel-server.mjs";

const TESTS_DIR = path.dirname(fileURLToPath(import.meta.url));
const HELPER_DIR = path.resolve(TESTS_DIR, "..");
const CLI = path.join(HELPER_DIR, "cli.mjs");

function runCli(args, { sockPath, input = "" }) {
  return new Promise((resolve, reject) => {
    const env = { ...process.env, BROWSEOKAY_AGENT_SOCK: sockPath };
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
    child.stdin.end(input);
  });
}

test("ntp CLI supports get, add (into folder), group, set --dedupe, config, and wallpaper", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-ws-ntp-"));
  const server = await startFakeAgentChannelServer(path.join(dir, "agent.sock"));
  t.after(async () => {
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const getRes = await runCli(["ntp", "get"], { sockPath: server.socketPath });
  assert.equal(getRes.status, 0);
  const initial = JSON.parse(getRes.stdout);
  assert.equal(initial.state.sites.length, 2);

  // Add into a folder (auto-created) + top-level duplicate for dedupe testing.
  const addRes = await runCli(
    ["ntp", "sites", "add", "--url", "deepseek.com", "--title", "DeepSeek", "--folder", "AI"],
    { sockPath: server.socketPath },
  );
  assert.equal(addRes.status, 0);
  let state = JSON.parse(addRes.stdout).state;
  assert.equal(state.sites[2].type, "folder");
  assert.equal(state.sites[2].title, "AI");
  assert.equal(state.sites[2].children[0].url, "https://deepseek.com");

  // Group existing top-level sites into a Dev folder.
  const groupRes = await runCli(
    ["ntp", "sites", "group", "--name", "Dev", "--urls", "github.com"],
    { sockPath: server.socketPath },
  );
  assert.equal(groupRes.status, 0);
  state = JSON.parse(groupRes.stdout).state;
  assert.ok(
    state.sites.some((s) => s.type === "folder" && s.title === "Dev" && s.children.length === 1),
  );

  // Bulk organize + dedupe via stdin.
  const bulk = JSON.stringify([
    { url: "https://google.com", title: "Google" },
    { url: "google.com", title: "Google Dup" },
    {
      type: "folder",
      title: "Tools",
      children: [
        { url: "https://github.com", title: "GitHub" },
        { url: "https://google.com", title: "Google In Folder Dup" },
      ],
    },
  ]);
  const setRes = await runCli(
    ["ntp", "sites", "set", "-", "--dedupe"],
    { sockPath: server.socketPath, input: bulk },
  );
  assert.equal(setRes.status, 0);
  state = JSON.parse(setRes.stdout).state;
  assert.equal(state.sites.length, 2);
  assert.equal(state.sites[1].children.length, 1);
  assert.equal(state.sites[1].children[0].url, "https://github.com");

  // Update layout config & wallpaper dim.
  const cfgRes = await runCli(
    ["ntp", "config", "set", "--key", "iconSize", "--value", "88"],
    { sockPath: server.socketPath },
  );
  assert.equal(cfgRes.status, 0);
  assert.equal(JSON.parse(cfgRes.stdout).state.config.iconSize, 88);

  const wpRes = await runCli(
    ["ntp", "wallpaper", "set", "--dim", "30", "--blur", "8"],
    { sockPath: server.socketPath },
  );
  assert.equal(wpRes.status, 0);
  assert.equal(JSON.parse(wpRes.stdout).state.dim, 30);
  assert.equal(JSON.parse(wpRes.stdout).state.blur, 8);
});

test("bookmarks CLI supports full folder & bookmark lifecycle with safety guards", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-ws-bm-"));
  const server = await startFakeAgentChannelServer(path.join(dir, "agent.sock"));
  t.after(async () => {
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const folderRes = await runCli(
    ["bookmarks", "add", "--title", "Agent Links"],
    { sockPath: server.socketPath },
  );
  assert.equal(folderRes.status, 0);
  const folderId = JSON.parse(folderRes.stdout).node.id;

  const urlRes = await runCli(
    ["bookmarks", "add", "--title", "OpenAI", "--url", "openai.com", "--parent", folderId],
    { sockPath: server.socketPath },
  );
  assert.equal(urlRes.status, 0);
  const urlNode = JSON.parse(urlRes.stdout).node;
  assert.equal(urlNode.url, "https://openai.com");

  const searchRes = await runCli(
    ["bookmarks", "list", "--query", "openai"],
    { sockPath: server.socketPath },
  );
  assert.equal(searchRes.status, 0);
  assert.equal(JSON.parse(searchRes.stdout).items.length, 1);

  const updRes = await runCli(
    ["bookmarks", "update", "--id", urlNode.id, "--title", "OpenAI Home"],
    { sockPath: server.socketPath },
  );
  assert.equal(updRes.status, 0);
  assert.equal(JSON.parse(updRes.stdout).node.title, "OpenAI Home");

  // Non-empty folder remove without --recursive must fail cleanly.
  const badRm = await runCli(
    ["bookmarks", "remove", "--id", folderId],
    { sockPath: server.socketPath },
  );
  assert.notEqual(badRm.status, 0);

  const okRm = await runCli(
    ["bookmarks", "remove", "--id", folderId, "--recursive"],
    { sockPath: server.socketPath },
  );
  assert.equal(okRm.status, 0);
});

test("prefs CLI enforces allowlist and coerces bool/int/enum values", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-ws-pref-"));
  const server = await startFakeAgentChannelServer(path.join(dir, "agent.sock"));
  t.after(async () => {
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const listRes = await runCli(["prefs", "list"], { sockPath: server.socketPath });
  assert.equal(listRes.status, 0);
  assert.ok(JSON.parse(listRes.stdout).prefs.some((p) => p.key === "appearance.color_scheme"));

  const setRes = await runCli(
    ["prefs", "set", "appearance.color_scheme", "dark"],
    { sockPath: server.socketPath },
  );
  assert.equal(setRes.status, 0);
  assert.equal(JSON.parse(setRes.stdout).values["appearance.color_scheme"], "dark");

  const boolRes = await runCli(
    ["prefs", "set", "browser.show_bookmark_bar", "false"],
    { sockPath: server.socketPath },
  );
  assert.equal(boolRes.status, 0);
  assert.equal(JSON.parse(boolRes.stdout).values["browser.show_bookmark_bar"], false);

  const intRes = await runCli(
    ["prefs", "set", "session.restore_on_startup", "1"],
    { sockPath: server.socketPath },
  );
  assert.equal(intRes.status, 0);
  assert.equal(JSON.parse(intRes.stdout).values["session.restore_on_startup"], 1);

  const blocked = await runCli(
    ["prefs", "set", "safebrowsing.enabled", "false"],
    { sockPath: server.socketPath },
  );
  assert.notEqual(blocked.status, 0);
});

test("globalThis.ego workspace bindings forward ntp/bookmarks/prefs RPCs", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-ws-ego-"));
  const server = await startFakeAgentChannelServer(path.join(dir, "agent.sock"));
  const client = await connectAgentChannel(server.socketPath);
  const bindings = installEgoBindings(client);
  t.after(async () => {
    bindings.dispose();
    client.close();
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const ntp = await globalThis.ego.ntpGetState();
  assert.equal(ntp.ok, true);
  const bm = await globalThis.ego.bookmarksAdd({ title: "Docs", url: "https://example.com" });
  assert.equal(bm.ok, true);
  const pref = await globalThis.ego.prefsSet({ "appearance.color_scheme": "light" });
  assert.equal(pref.values["appearance.color_scheme"], "light");
});

test("bare control command prints help without connecting to a socket", async () => {
  const res = await runCli(["control"], {
    sockPath: path.join(os.tmpdir(), "nonexistent-browseokay-sock.sock"),
  });
  assert.equal(res.status, 0);
  assert.match(res.stdout, /Usage:\s+browseokay control start/);
});

test("control status forwards --space id to setAgentTaskState", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-ws-ctrl-"));
  const server = await startFakeAgentChannelServer(path.join(dir, "agent.sock"));
  t.after(async () => {
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  const stubSdk = path.join(dir, "stub-sdk.mjs");
  fs.writeFileSync(
    stubSdk,
    "export function installEgoSdk() {}\nexport async function disposeEgoSdk() {}\n",
  );

  const created = await runCli(
    ["nodejs", "--sdk-path", stubSdk, "-e", 'const sp = await ego.createTaskSpace("ctrl-test"); console.log(JSON.stringify({ id: sp.id }));'],
    { sockPath: server.socketPath },
  );
  assert.equal(created.status, 0);
  const { id } = JSON.parse(created.stdout.trim().split("\n")[0]);

  const statusRes = await runCli(
    ["control", "status", "working", "--space", String(id)],
    { sockPath: server.socketPath },
  );
  assert.equal(statusRes.status, 0);
});

test("subscribeBrowserEvents pushes browser.contextChanged until unsubscribed", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-ws-events-"));
  const server = await startFakeAgentChannelServer(path.join(dir, "agent.sock"));
  const client = await connectAgentChannel(server.socketPath);
  const bindings = installEgoBindings(client);
  t.after(async () => {
    bindings.dispose();
    client.close();
    await server.close();
    fs.rmSync(dir, { recursive: true, force: true });
  });

  /** @type {any[]} */
  const received = [];
  const off = globalThis.ego.onBrowserEvent((evt) => received.push(evt));

  const sub = await globalThis.ego.subscribeBrowserEvents();
  assert.equal(sub.ok, true);
  assert.equal(sub.subscribed, true);
  assert.equal(sub.snapshot.connected, true);

  server.pushBrowserEvent("tab_created", {
    connected: true,
    spaceId: 1,
    spaceName: "Space 1",
    ownership: "user",
    url: "https://example.com/",
    title: "Example Domain",
    tabs: [
      { index: 0, url: "https://example.com/", title: "Example Domain", targetId: "T2", active: true },
    ],
  });
  await new Promise((r) => setTimeout(r, 40));
  assert.equal(received.length, 1);
  assert.equal(received[0].event, "browser.contextChanged");
  assert.equal(received[0].reason, "tab_created");
  assert.equal(received[0].data.url, "https://example.com/");

  const unsub = await globalThis.ego.unsubscribeBrowserEvents();
  assert.equal(unsub.ok, true);
  assert.equal(unsub.subscribed, false);
  server.pushBrowserEvent("tab_closed");
  await new Promise((r) => setTimeout(r, 40));
  assert.equal(received.length, 1);
  off();
});
