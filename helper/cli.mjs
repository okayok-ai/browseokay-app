#!/usr/bin/env node
/**
 * Phase 1 browseokay-browser CLI — ego-compatible surface:
 *   browseokay-browser nodejs [--sdk-path <path>] [-e <script>]
 *   browseokay-browser skill [--sdk-path <path>]
 *   browseokay-browser -h | --help | -v | --version
 *
 * Faithful: same subcommands agents use with ego-browser (subset needed for SDK).
 * Import/upgrade product commands deferred until packaging matches App (document).
 */

import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { pathToFileURL } from "node:url";
import vm from "node:vm";
import { connectAgentChannel } from "./agent-channel-client.mjs";
import { installEgoBindings } from "./ego-bindings.mjs";

const HELPER_VERSION = "0.0.1-phase1";

function defaultSocketPath() {
  if (process.env.BROWSEOKAY_AGENT_SOCK) {
    return process.env.BROWSEOKAY_AGENT_SOCK;
  }
  if (process.platform === "darwin") {
    return path.join(
      os.homedir(),
      "Library",
      "Application Support",
      "Browseokay",
      "agent.sock",
    );
  }
  // Windows parallel track owns win path; Mac helper keeps POSIX default.
  return path.join(os.homedir(), ".browseokay", "agent.sock");
}

function printHelp() {
  process.stdout.write(`browseokay-browser

Usage:
  browseokay-browser help
  browseokay-browser skill [--sdk-path <index.js>]
  browseokay-browser nodejs --sdk-path <index.js> [-e <script>]
  browseokay-browser nodejs --sdk-path <index.js> < script.js

Phase 1 notes:
  - Implements ego-compatible nodejs/skill entry for Browseokay AgentChannel.
  - Requires Browseokay.app AgentChannel socket (or BROWSEOKAY_AGENT_SOCK).
  - import/upgrade product commands: not in Phase 1 (use ego lite App for those).

Global Options:
  --help, -h                 Show help
  --version, -v              Show helper version
  --sdk-path <path>          Path to ego-browser SDK index.js
`);
}

function parseArgs(argv) {
  const args = argv.slice(2);
  /** @type {Record<string, string | boolean>} */
  const out = { _: [] };
  for (let i = 0; i < args.length; i++) {
    const a = args[i];
    if (a === "-h" || a === "--help") out.help = true;
    else if (a === "-v" || a === "--version") out.version = true;
    else if (a === "--sdk-path") {
      out.sdkPath = args[++i];
    } else if (a === "-e" || a === "--eval") {
      out.eval = args[++i];
    } else if (a.startsWith("-")) {
      throw new Error(`Unknown option: ${a}`);
    } else {
      /** @type {string[]} */ (out._).push(a);
    }
  }
  return out;
}

async function readStdin() {
  const chunks = [];
  for await (const chunk of process.stdin) {
    chunks.push(chunk);
  }
  return Buffer.concat(chunks).toString("utf8");
}

async function loadSdk(sdkPath) {
  const resolved = path.resolve(sdkPath);
  if (!fs.existsSync(resolved)) {
    throw new Error(`SDK not found: ${resolved}`);
  }
  return import(pathToFileURL(resolved).href);
}

async function runNodejs(opts) {
  const sdkPath = opts.sdkPath;
  if (!sdkPath || typeof sdkPath !== "string") {
    throw new Error("nodejs requires --sdk-path <index.js>");
  }

  const socketPath = defaultSocketPath();
  const client = await connectAgentChannel(socketPath);
  const installed = installEgoBindings(client, {
    currentVersion: HELPER_VERSION,
  });

  const sdk = await loadSdk(sdkPath);
  if (typeof sdk.installEgoSdk === "function") {
    sdk.installEgoSdk(globalThis);
  }

  const source =
    typeof opts.eval === "string" ? opts.eval : await readStdin();

  let disposeSdk = async () => {};
  if (typeof sdk.disposeEgoSdk === "function") {
    disposeSdk = () => sdk.disposeEgoSdk();
  }

  try {
    // Phase 1: evaluate user script as classic async body (ego embeds Node similarly).
    // Syntax errors: report message; V8 may attach line/column on the Error.
    const wrapped = `(async () => {\n${source}\n})()`;
    const script = new vm.Script(wrapped, {
      filename: "browseokay-browser-user-script.js",
    });
    await script.runInThisContext({ displayErrors: true });
  } catch (err) {
    if (err instanceof SyntaxError) {
      process.stderr.write(`SyntaxError: ${err.message}\n`);
      process.exitCode = 1;
    } else {
      throw err;
    }
  } finally {
    try {
      await disposeSdk();
    } catch {
      /* ignore */
    }
    installed.dispose();
    client.close();
  }
}

async function runSkill(opts) {
  // Prefer SDK-bundled guide when --sdk-path given; else print short Phase-1 note.
  if (opts.sdkPath) {
    const sdkPath = path.resolve(String(opts.sdkPath));
    const skillBody = path.resolve(
      path.dirname(sdkPath),
      "../../skill-body/SKILL.md",
    );
    // dist/out/index.js → package/ego-browser/skill-body
    const candidates = [
      path.resolve(path.dirname(sdkPath), "../skill-body/SKILL.md"),
      path.resolve(path.dirname(sdkPath), "../../skill-body/SKILL.md"),
      path.resolve(
        path.dirname(sdkPath),
        "../../../package/ego-browser/skill-body/SKILL.md",
      ),
    ];
    for (const candidate of candidates) {
      if (fs.existsSync(candidate)) {
        const text = fs.readFileSync(candidate, "utf8");
        process.stdout.write(
          `[browseokay-browser:skill] ego-browser usage guide (phase1 pass-through)\n\n`,
        );
        process.stdout.write(text);
        if (!text.endsWith("\n")) process.stdout.write("\n");
        process.stdout.write(`[browseokay-browser:skill] end of guide\n`);
        return;
      }
    }
  }
  process.stdout.write(
    `[browseokay-browser:skill] Phase 1: pass --sdk-path to a built ego-browser index.js to print the upstream usage guide.\n`,
  );
}

async function main() {
  let opts;
  try {
    opts = parseArgs(process.argv);
  } catch (err) {
    process.stderr.write(String(err instanceof Error ? err.message : err) + "\n");
    process.exitCode = 2;
    return;
  }

  if (opts.help) {
    printHelp();
    return;
  }
  if (opts.version) {
    process.stdout.write(`browseokay-browser ${HELPER_VERSION}\n`);
    return;
  }

  const positional = /** @type {string[]} */ (opts._);
  const cmd = positional[0] || "help";

  if (cmd === "help") {
    printHelp();
    return;
  }
  if (cmd === "skill") {
    await runSkill(opts);
    return;
  }
  if (cmd === "nodejs") {
    await runNodejs(opts);
    return;
  }

  process.stderr.write(`Unknown command: ${cmd}\n`);
  printHelp();
  process.exitCode = 2;
}

main().catch((err) => {
  process.stderr.write(
    (err instanceof Error ? err.stack || err.message : String(err)) + "\n",
  );
  process.exitCode = 1;
});
