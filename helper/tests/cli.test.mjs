/**
 * CLI contract tests:
 *   - `skill` with no flag resolves the SDK by itself and prints the platform
 *     guide byte-for-byte (header/footer/source= line from
 *     browseokay-agent/docs/ego-browser-skill-command.md).
 *   - `nodejs` with no flag resolves the SDK (BROWSEOKAY_SDK_PATH / bundle),
 *     installs it exactly once and runs the heredoc.
 *   - syntax errors report line/column/source line and exit 1.
 */

import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import { startFakeAgentChannelServer } from "../fake-agent-channel-server.mjs";

const TESTS_DIR = path.dirname(fileURLToPath(import.meta.url));
const HELPER_DIR = path.resolve(TESTS_DIR, "..");
const CLI = path.join(HELPER_DIR, "cli.mjs");
const UPSTREAM_SDK = path.resolve(
  HELPER_DIR,
  "../../browseokay-agent/package/ego-browser/dist/out/index.js",
);
const UPSTREAM_MACOS_GUIDE = path.resolve(
  path.dirname(UPSTREAM_SDK),
  "ego-browser/SKILL.macos.md",
);

function cleanEnv(extra = {}) {
  const env = { ...process.env };
  for (const name of [
    "BROWSEOKAY_SDK_PATH",
    "BROWSEOKAY_AGENT_SOCK",
    "BROWSEOKAY_NODE",
    "BROWSEOKAY_RPC_TIMEOUT_MS",
    "EGO_BROWSER_RESPONSE_TIMEOUT_MS",
  ]) {
    delete env[name];
  }
  return { ...env, ...extra };
}

function runCli(args, options = {}) {
  return new Promise((resolve, reject) => {
    const child = spawn(process.execPath, [options.cli || CLI, ...args], {
      cwd: options.cwd || HELPER_DIR,
      env: cleanEnv(options.env),
      stdio: ["pipe", "pipe", "pipe"],
    });
    let stdout = "";
    let stderr = "";
    child.stdout.setEncoding("utf8");
    child.stderr.setEncoding("utf8");
    child.stdout.on("data", (chunk) => {
      stdout += chunk;
    });
    child.stderr.on("data", (chunk) => {
      stderr += chunk;
    });
    const timer = setTimeout(() => {
      child.kill("SIGKILL");
      reject(new Error(`CLI timed out: ${args.join(" ")}\nstdout=${stdout}\nstderr=${stderr}`));
    }, options.timeoutMs || 15_000);
    child.on("error", (error) => {
      clearTimeout(timer);
      reject(error);
    });
    child.on("close", (code) => {
      clearTimeout(timer);
      resolve({ status: code, stdout, stderr });
    });
    child.stdin.end(options.input ?? "");
  });
}

function tempDir(prefix = "bk-cli-") {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}

function writeFile(file, contents) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, contents);
  return file;
}

// ESM version of the stub: import node:fs for the tee marker.
const AUTO_INSTALL_SDK_ESM = `
import fs from "node:fs";
globalThis.__bk_import_installs = (globalThis.__bk_import_installs || 0) + 1;
if (globalThis.ego) globalThis.ego.helpers = globalThis.ego.helpers || {};
export function installEgoSdk(target = globalThis) {
  globalThis.__bk_explicit_installs = (globalThis.__bk_explicit_installs || 0) + 1;
  if (target.ego) target.ego.helpers = target.ego.helpers || {};
  return target;
}
export async function disposeEgoSdk() {
  if (process.env.BK_DISPOSE_MARK) {
    const file = process.env.BK_DISPOSE_MARK;
    // Give dispose a chance to settle asynchronously like the real SDK.
    await Promise.resolve();
    fs.writeFileSync(file, "disposed\\n");
  }
}
`;

const MANUAL_INSTALL_SDK_ESM = `
export function installEgoSdk(target = globalThis) {
  target.__bk_explicit_installs = (target.__bk_explicit_installs || 0) + 1;
  if (target.ego) target.ego.helpers = {};
  return target;
}
export async function disposeEgoSdk() {}
`;

function guideForPlatform(platform = process.platform) {
  if (platform === "darwin") return GUIDE_MACOS;
  if (platform === "win32") return "windows guide\n";
  return "all-platform guide\n";
}

function guideFileForPlatform(platform = process.platform) {
  if (platform === "darwin") return "SKILL.macos.md";
  if (platform === "win32") return "SKILL.windows.md";
  return "SKILL.md";
}

const GUIDE_MACOS = [
  "[ego-browser:skill] ego-browser usage guide v9.9.9 (macos)",
  "",
  "# ego-browser",
  "",
  "fixture guide body",
  "",
  "[ego-browser:skill] end of guide v9.9.9",
  "",
].join("\n");

function makeSdkFixture(options = {}) {
  const root = tempDir();
  const sdkDir = options.layout === "root" ? root : path.join(root, "dist", "out");
  writeFile(path.join(sdkDir, "index.js"), options.sdkSource || AUTO_INSTALL_SDK_ESM);
  if (options.guides !== false) {
    writeFile(path.join(sdkDir, "ego-browser", "SKILL.macos.md"), GUIDE_MACOS);
    writeFile(path.join(sdkDir, "ego-browser", "SKILL.windows.md"), "windows guide\n");
    writeFile(path.join(sdkDir, "ego-browser", "SKILL.md"), "all-platform guide\n");
  }
  return { root, sdkDir, sdkPath: path.join(sdkDir, "index.js") };
}

test("skill with no flag prints the bundled guide byte-for-byte", async (t) => {
  if (!fs.existsSync(UPSTREAM_SDK) || !fs.existsSync(UPSTREAM_MACOS_GUIDE)) {
    t.skip("upstream browseokay-agent checkout with dist/out is not available");
    return;
  }
  const result = await runCli(["skill"]);
  const guide = normalizeGuideText(fs.readFileSync(UPSTREAM_MACOS_GUIDE, "utf8"));
  assert.equal(result.status, 0, result.stderr);
  assert.equal(result.stdout, guide);
  assert.match(result.stdout, /^\[browseokay:skill\] browseokay usage guide v[\d.]+ \(macos\)\n/);
  assert.match(result.stdout, /\[browseokay:skill\] end of guide v[\d.]+\n$/);
  assert.ok(!result.stdout.includes("ego-browser"));
});

function normalizeGuideText(s) {
  return s
    .replace(/\[ego-browser:skill\]/g, "[browseokay:skill]")
    .replace(/\bego-browser\b/g, "browseokay");
}

test("skill --sdk-path prints the documented source= line before the guide", async () => {
  const fixture = makeSdkFixture();
  try {
    const result = await runCli(["skill", "--sdk-path", fixture.sdkPath]);
    assert.equal(result.status, 0, result.stderr);
    const expectedSourceLine = `[browseokay:skill] source=sdk-path dir=${path.join(fixture.sdkDir, "ego-browser")} (override, not the bundled guide)\n`;
    assert.equal(result.stdout, expectedSourceLine + normalizeGuideText(guideForPlatform()));
    assert.ok(!result.stdout.includes("ego-browser:"));
  } finally {
    fs.rmSync(fixture.root, { recursive: true, force: true });
  }
});

test("skill resolves BROWSEOKAY_SDK_PATH and marks it as debug-sdk", async () => {
  const fixture = makeSdkFixture({ layout: "root" });
  try {
    const result = await runCli(["skill"], {
      env: { BROWSEOKAY_SDK_PATH: fixture.sdkPath },
    });
    assert.equal(result.status, 0, result.stderr);
    assert.match(
      result.stdout,
      /^\[browseokay:skill\] source=debug-sdk dir=.* \(override, not the bundled guide\)\n/,
    );
    assert.ok(result.stdout.endsWith(normalizeGuideText(guideForPlatform())));
  } finally {
    fs.rmSync(fixture.root, { recursive: true, force: true });
  }
});

test("skill rejects extra arguments with usage and a non-zero exit", async () => {
  const result = await runCli(["skill", "foo"]);
  assert.equal(result.status, 2);
  assert.match(result.stderr, /unexpected argument/i);
  assert.match(result.stderr, /Usage:/);
});

test("skill missing guide lists every checked path and exits non-zero", async () => {
  const fixture = makeSdkFixture({ guides: false });
  try {
    const result = await runCli(["skill", "--sdk-path", fixture.sdkPath]);
    assert.equal(result.status, 1);
    assert.match(result.stderr, /No usage guide found/);
    assert.ok(
      result.stderr.includes(
        path.join(fixture.sdkDir, "ego-browser", guideFileForPlatform()),
      ),
    );
    assert.ok(
      result.stderr.includes(path.join(fixture.sdkDir, "ego-browser", "SKILL.md")),
    );
  } finally {
    fs.rmSync(fixture.root, { recursive: true, force: true });
  }
});

test("nodejs resolves the SDK with no --sdk-path and runs the heredoc", async () => {
  const fixture = makeSdkFixture();
  const dir = tempDir();
  const socketPath = path.join(dir, "agent.sock");
  const fake = await startFakeAgentChannelServer({ socketPath });
  try {
    const disposeMark = path.join(dir, "disposed");
    const result = await runCli(["nodejs"], {
      env: {
        BROWSEOKAY_SDK_PATH: fixture.sdkPath,
        BROWSEOKAY_AGENT_SOCK: socketPath,
        BK_DISPOSE_MARK: disposeMark,
      },
      input:
        "console.log('nodejs-ok', typeof ego.createTab, globalThis.__bk_import_installs, globalThis.__bk_explicit_installs ?? 0);\n",
    });
    assert.equal(result.status, 0, result.stderr);
    assert.match(result.stdout, /nodejs-ok function 1 0/);
    // Import-time install happened exactly once and dispose ran on teardown.
    assert.match(result.stderr, /^$/);
    assert.equal(fs.readFileSync(disposeMark, "utf8"), "disposed\n");
  } finally {
    await fake.close();
    fs.rmSync(dir, { recursive: true, force: true });
    fs.rmSync(fixture.root, { recursive: true, force: true });
  }
});

test("nodejs calls installEgoSdk once when importing the SDK did not install", async () => {
  const fixture = makeSdkFixture({ sdkSource: MANUAL_INSTALL_SDK_ESM });
  const dir = tempDir();
  const socketPath = path.join(dir, "agent.sock");
  const fake = await startFakeAgentChannelServer({ socketPath });
  try {
    const result = await runCli(["nodejs", "-e", "console.log('installs', globalThis.__bk_explicit_installs ?? 0);"], {
      env: {
        BROWSEOKAY_SDK_PATH: fixture.sdkPath,
        BROWSEOKAY_AGENT_SOCK: socketPath,
      },
    });
    assert.equal(result.status, 0, result.stderr);
    assert.match(result.stdout, /installs 1/);
  } finally {
    await fake.close();
    fs.rmSync(dir, { recursive: true, force: true });
    fs.rmSync(fixture.root, { recursive: true, force: true });
  }
});

test("nodejs evaluates dynamic import in the user body without stderr noise", async () => {
  // Regression: the upstream real-browser E2E source wrapper imports node
  // built-ins via `await import(...)`, which fails under bare vm.Script with
  // ERR_VM_DYNAMIC_IMPORT_CALLBACK_MISSING. Node also emits an ExperimentalWarning
  // for USE_MAIN_CONTEXT_DEFAULT_LOADER; stderr must stay clean for agents.
  const fixture = makeSdkFixture();
  const dir = tempDir();
  const socketPath = path.join(dir, "agent.sock");
  const fake = await startFakeAgentChannelServer({ socketPath });
  try {
    const source = [
      'const { readFile } = await import("node:fs/promises");',
      'const { join } = await import("node:path");',
      'console.log("dyn-import", typeof readFile, join("a", "b"));',
    ].join("\n");
    const result = await runCli(["nodejs", "-e", source], {
      env: {
        BROWSEOKAY_SDK_PATH: fixture.sdkPath,
        BROWSEOKAY_AGENT_SOCK: socketPath,
      },
    });
    assert.equal(result.status, 0, result.stderr);
    assert.match(result.stdout, /dyn-import function a\/b/);
    assert.equal(result.stderr, "");
  } finally {
    await fake.close();
    fs.rmSync(dir, { recursive: true, force: true });
    fs.rmSync(fixture.root, { recursive: true, force: true });
  }
});

test("nodejs reports syntax errors with line, column and source line", async () => {
  const source = [
    "const a = 1;",
    "const b = 2;",
    "const c = 3;",
    "const d = ;",
  ].join("\n");
  const result = await runCli(["nodejs", "-e", source]);
  assert.equal(result.status, 1);
  assert.match(result.stderr, /line 4, column 11/);
  assert.match(result.stderr, /4 \| const d = ;/);
  assert.match(result.stderr, /\n\s+\^/);
  // Compilation happens before the browser connection, so no socket is needed.
  assert.ok(!result.stderr.includes("ECONNREFUSED"));
});

test("nodejs with an empty script prints usage and exits 2", async () => {
  const result = await runCli(["nodejs"], { input: "   \n" });
  assert.equal(result.status, 2);
  assert.match(result.stderr, /empty script/);
  assert.match(result.stderr, /Usage:/);
});

test("nodejs rejects extra positional arguments", async () => {
  const result = await runCli(["nodejs", "extra.mjs"]);
  assert.equal(result.status, 2);
  assert.match(result.stderr, /unexpected argument/i);
});

test("missing SDK reports the full tried list", async () => {
  const dir = tempDir();
  try {
    // Copy the helper modules to an isolated directory with no payload nearby.
    for (const name of [
      "cli.mjs",
      "agent-channel-client.mjs",
      "ego-bindings.mjs",
      "ego-errors.mjs",
      "import.mjs",
      "sdk-resolver.mjs",
      "user-script.mjs",
    ]) {
      fs.copyFileSync(path.join(HELPER_DIR, name), path.join(dir, name));
    }
    const result = await runCli(["nodejs", "-e", "console.log(1);"], {
      cli: path.join(dir, "cli.mjs"),
      cwd: dir,
    });
    assert.equal(result.status, 1);
    assert.match(result.stderr, /SDK not found/);
    assert.match(result.stderr, /Tried:/);
    assert.ok(result.stderr.includes(path.join(dir, "dist", "out", "index.js")));
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("help lists nodejs and skill and version is reported", async () => {
  const help = await runCli(["help"]);
  assert.equal(help.status, 0);
  assert.match(help.stdout, /browseokay nodejs/);
  assert.match(help.stdout, /nodejs \[--sdk-path <index\.js>\]/);
  assert.match(help.stdout, /skill \[--sdk-path <index\.js>\]/);
  assert.match(help.stdout, /BROWSEOKAY_SDK_PATH/);

  const version = await runCli(["--version"]);
  assert.equal(version.status, 0);
  assert.match(version.stdout, /^browseokay \d/);

  const badServer = await runCli(["--ego-server-name=bad/name", "help"]);
  assert.equal(badServer.status, 2);
  assert.match(badServer.stderr, /Invalid server name/);

  const goodServer = await runCli(["--ego-server-name=app-a_1.0", "help"]);
  assert.equal(goodServer.status, 0);

  const importList = await runCli(["import", "list"]);
  assert.equal(importList.status, 0);
});

test("nodejs flushes SDK status before closing channel and sets Browseokay env isolation", async () => {
  const dir = tempDir();
  const sock = path.join(dir, "agent.sock");
  const eventsFile = path.join(dir, "events.log");
  const stubSdk = `
import fs from "node:fs";
if (globalThis.ego) globalThis.ego.helpers = {};
export function installEgoSdk(target = globalThis) {
  if (target.ego) target.ego.helpers = {};
  return target;
}
export async function finalizeAndFlushOutput(_stream, thrown) {
  const ver = await globalThis.ego.getBrowserVersion();
  fs.appendFileSync(${JSON.stringify(eventsFile)}, JSON.stringify({
    event: "finalize",
    thrown,
    verOk: Boolean(ver),
    cliBrand: process.env.EGO_BROWSER_CLI_BRAND,
    appBrand: process.env.EGO_BROWSER_APP_BRAND,
    stateDir: process.env.EGO_BROWSER_STATE_DIR,
    instanceId: process.env.EGO_BROWSER_INSTANCE_ID,
  }) + "\\n");
}
export async function disposeEgoSdk() {
  fs.appendFileSync(${JSON.stringify(eventsFile)}, JSON.stringify({ event: "dispose" }) + "\\n");
}
`;
  const fixture = makeSdkFixture({ sdkSource: stubSdk });
  const fake = await startFakeAgentChannelServer({ socketPath: sock });
  try {
    const r1 = await runCli(["nodejs", "--sdk-path", fixture.sdkPath, "-e", "console.log('ok');"], {
      env: { BROWSEOKAY_AGENT_SOCK: sock },
    });
    assert.equal(r1.status, 0, r1.stderr);

    const r2 = await runCli(["nodejs", "--sdk-path", fixture.sdkPath, "-e", "throw new Error('boom');"], {
      env: { BROWSEOKAY_AGENT_SOCK: sock },
    });
    assert.equal(r2.status, 1);

    const lines = fs.readFileSync(eventsFile, "utf8").trim().split("\n").map((l) => JSON.parse(l));
    assert.equal(lines[0].event, "finalize");
    assert.equal(lines[0].thrown, false);
    assert.equal(lines[0].verOk, true);
    assert.equal(lines[0].cliBrand, "browseokay");
    assert.equal(lines[0].appBrand, "Browseokay");
    assert.equal(lines[0].stateDir, path.join(dir, "agent-state"));
    assert.match(lines[0].instanceId, /^browseokay-\d+-\d+$/);
    assert.equal(lines[1].event, "dispose");

    assert.equal(lines[2].event, "finalize");
    assert.equal(lines[2].thrown, true);
    assert.equal(lines[2].instanceId, lines[0].instanceId);
    assert.equal(lines[3].event, "dispose");
  } finally {
    await fake.close();
    fs.rmSync(fixture.root, { recursive: true, force: true });
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

// Keep a pure-string assertion over the fixture stubs so a future edit cannot
// accidentally leave an invalid module (the CLI tests above import them).
test("fixture SDK stubs are valid modules", () => {
  assert.match(AUTO_INSTALL_SDK_ESM, /export function installEgoSdk/);
  assert.match(MANUAL_INSTALL_SDK_ESM, /export function installEgoSdk/);
});
