#!/usr/bin/env node
/**
 * Browseokay browser helper CLI:
 *   browseokay nodejs [--sdk-path <index.js>] [-e <script>] [< script.js]
 *   browseokay skill  [--sdk-path <index.js>]
 *   browseokay import list
 *   browseokay -h | --help | -v | --version
 *
 * Also invoked via the compatible `browseokay` symlink alias. Both
 * `nodejs` and `skill` resolve the SDK bundle automatically:
 *   --sdk-path > BROWSEOKAY_SDK_PATH > bundle next to this helper.
 */

import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { connectAgentChannel } from "./agent-channel-client.mjs";
import { installEgoBindings } from "./ego-bindings.mjs";
import { importBrowserProfile, listImportSources } from "./import.mjs";
import {
  ensureSdkInstalled,
  resolveSdkPath,
  resolveSkillGuide,
} from "./sdk-resolver.mjs";
import { compileUserScript } from "./user-script.mjs";

const HELPER_DIR = path.dirname(fileURLToPath(import.meta.url));
const HELPER_VERSION = "0.1.0.12";

const USAGE = `Usage:
  browseokay nodejs [--sdk-path <index.js>] [-e <script> | -f <script.mjs>] [--arg key=val ...] [--params '<json>'] [< script.js]
  browseokay read [options]
  browseokay skill [--sdk-path <index.js>]
  browseokay ntp <get|sites|config|wallpaper> [options]
  browseokay bookmarks <list|add|update|move|remove> [options]
  browseokay prefs <list|get|set> [options]
  browseokay control <start|status|stop> [options]
  browseokay record <start|status|stop> [options]
  browseokay import list
  browseokay import --browser <chrome|edge|brave|arc> [--profile <dir>]
  browseokay help
  browseokay --version
`;

function printHelp() {
  process.stdout.write(`browseokay ${HELPER_VERSION}

${USAGE}
Commands:
  nodejs [--sdk-path <index.js>] [-e <script> | -f <script.mjs>] [--arg k=v]
        Run a browser script. The script is read from stdin when -e and -f are
        omitted. Passes --arg / --params as frozen globalThis.params & args.
        The SDK bundle is resolved automatically (--sdk-path, then
        BROWSEOKAY_SDK_PATH, then the bundle shipped beside this helper).
  read [options]
        Read the active user tab (text, headings, tables, links) read-only and
        non-invasively without showing a takeover overlay.
  skill [--sdk-path <index.js>]
        Print the usage guide for this browser version. Resolution is the same
        as for nodejs, so the guide always matches the runtime.
  ntp <get|sites|config|wallpaper> [options]
        Inspect or organize New Tab Page shortcuts, folders, layout, and wallpaper.
  bookmarks <list|add|update|move|remove> [options]
        Inspect and organize browser bookmarks and bookmark folders.
  prefs <list|get|set> [options]
        Inspect or update allowlisted browser preferences safely.
  control <start|status|stop> [options]
        Engage, update, or release the unified Agent control overlay on a user Space.
  record <start|status|stop> [options]
        Record user actions non-blockingly in a user Space via CDP sensor.
  import list
        List installed Chrome/Edge/Brave/Arc profiles available for import.
  import --browser <browser> [--profile <dir>]
        Import bookmarks from the given browser profile into Browseokay.

Global Options:
  --sdk-path <path>          Explicit SDK index.js (overrides automatic lookup)
  -e, --eval <script>        Script text instead of stdin
  -f, --file <path>          Run a script file directly (ideal for Skill scripts/)
  --arg <key=value>          Pass a parameter into globalThis.params (repeatable)
  --params <json>            JSON object merged into globalThis.params
  --server-name <name>       Connect to a named browser service socket
  --ego-server-name=<name>   Alias for --server-name (up to 64 [A-Za-z0-9._-])
  --help, -h                 Show help
  --version, -v              Show helper version

Environment:
  BROWSEOKAY_SDK_PATH        SDK index.js for development (debug-sdk override)
  BROWSEOKAY_AGENT_SOCK      AgentChannel socket (default:
                             ~/Library/Application Support/Browseokay/agent.sock)
  BROWSEOKAY_RPC_TIMEOUT_MS  RPC timeout in milliseconds (default 30000)
`);
}

/**
 * @param {string[]} argv
 * @returns {{ _: string[], help?: boolean, version?: boolean, sdkPath?: string, eval?: string }}
 */
function parseArgs(argv) {
  const args = argv.slice(2);
  /** @type {{ _: string[], help?: boolean, version?: boolean, sdkPath?: string, eval?: string, file?: string, rawArgs: string[], paramsJson?: string, serverName?: string }} */
  const out = { _: [], rawArgs: [] };
  for (let i = 0; i < args.length; i += 1) {
    const arg = args[i];
    if (arg === "-h" || arg === "--help") {
      out.help = true;
    } else if (arg === "-v" || arg === "--version") {
      out.version = true;
    } else if (arg === "--sdk-path") {
      const value = args[++i];
      if (value === undefined || value.startsWith("-")) {
        throw new Error("Missing value for --sdk-path");
      }
      out.sdkPath = value;
    } else if (arg.startsWith("--sdk-path=")) {
      out.sdkPath = arg.slice("--sdk-path=".length);
    } else if (arg === "--server-name" || arg === "--ego-server-name") {
      const value = args[++i];
      if (value === undefined || value.startsWith("-")) {
        throw new Error(`Missing value for ${arg}`);
      }
      out.serverName = validateServerName(value);
    } else if (
      arg.startsWith("--server-name=") ||
      arg.startsWith("--ego-server-name=")
    ) {
      const eq = arg.indexOf("=");
      out.serverName = validateServerName(arg.slice(eq + 1));
    } else if (arg === "-e" || arg === "--eval") {
      const value = args[++i];
      if (value === undefined) throw new Error("Missing value for -e/--eval");
      out.eval = value;
    } else if (arg.startsWith("--eval=")) {
      out.eval = arg.slice("--eval=".length);
    } else if (arg === "-f" || arg === "--file") {
      const value = args[++i];
      if (value === undefined || value.startsWith("-")) {
        throw new Error("Missing value for -f/--file");
      }
      out.file = value;
    } else if (arg.startsWith("--file=")) {
      out.file = arg.slice("--file=".length);
    } else if (arg === "--arg") {
      const value = args[++i];
      if (value === undefined) throw new Error("Missing value for --arg");
      out.rawArgs.push(value);
    } else if (arg.startsWith("--arg=")) {
      out.rawArgs.push(arg.slice("--arg=".length));
    } else if (arg === "--params") {
      const value = args[++i];
      if (value === undefined) throw new Error("Missing value for --params");
      out.paramsJson = value;
    } else if (arg.startsWith("--params=")) {
      out.paramsJson = arg.slice("--params=".length);
    } else if (arg === "--browser") {
      const value = args[++i];
      if (value === undefined || value.startsWith("-")) {
        throw new Error("Missing value for --browser");
      }
      out.browser = value;
    } else if (arg.startsWith("--browser=")) {
      out.browser = arg.slice("--browser=".length);
    } else if (arg === "--profile") {
      const value = args[++i];
      if (value === undefined || value.startsWith("-")) {
        throw new Error("Missing value for --profile");
      }
      out.profile = value;
    } else if (arg.startsWith("--profile=")) {
      out.profile = arg.slice("--profile=".length);
    } else if (arg === "--target-dir") {
      const value = args[++i];
      if (value === undefined || value.startsWith("-")) {
        throw new Error("Missing value for --target-dir");
      }
      out.targetDir = value;
    } else if (arg.startsWith("--target-dir=")) {
      out.targetDir = arg.slice("--target-dir=".length);
    } else if (arg.startsWith("-") && arg !== "-") {
      throw new Error(`Unknown option: ${arg}`);
    } else {
      out._.push(arg);
    }
  }
  return out;
}

function validateServerName(name) {
  if (!/^[A-Za-z0-9._-]{1,64}$/.test(name)) {
    throw new Error(
      "Invalid server name: expected 1-64 ASCII letters, digits, '-', '_', or '.'",
    );
  }
  return name;
}

async function readStdin() {
  const chunks = [];
  for await (const chunk of process.stdin) {
    chunks.push(chunk);
  }
  return Buffer.concat(chunks).toString("utf8");
}

function defaultSocketPath(serverName) {
  if (process.env.BROWSEOKAY_AGENT_SOCK) {
    return process.env.BROWSEOKAY_AGENT_SOCK;
  }
  const file = serverName ? `agent-${serverName}.sock` : "agent.sock";
  if (process.platform === "darwin") {
    return path.join(
      os.homedir(),
      "Library",
      "Application Support",
      "Browseokay",
      file,
    );
  }
  // Windows parallel track owns win path; Mac helper keeps POSIX default.
  return path.join(os.homedir(), ".browseokay", file);
}

/**
 * @param {string | undefined} explicitPath
 * @returns {{ path: string, source: "sdk-path" | "debug-sdk" | "bundled", tried: string[] }}
 */
function resolveSdk(explicitPath) {
  return resolveSdkPath({
    explicitPath,
    envPath: process.env.BROWSEOKAY_SDK_PATH,
    helperDir: HELPER_DIR,
  });
}

function buildScriptParams(opts) {
  /** @type {Record<string, unknown>} */
  const params = {};
  if (typeof opts.paramsJson === "string") {
    let parsed;
    try {
      parsed = JSON.parse(opts.paramsJson);
    } catch (err) {
      throw new Error(
        `nodejs: invalid JSON for --params: ${err instanceof Error ? err.message : String(err)}`,
      );
    }
    if (!parsed || typeof parsed !== "object" || Array.isArray(parsed)) {
      throw new Error("nodejs: --params must be a JSON object");
    }
    Object.assign(params, parsed);
  }
  for (const entry of opts.rawArgs || []) {
    const eq = entry.indexOf("=");
    if (eq <= 0) {
      throw new Error(`nodejs: --arg must be key=value (got ${JSON.stringify(entry)})`);
    }
    const key = entry.slice(0, eq).trim();
    if (!key) {
      throw new Error(`nodejs: --arg key cannot be empty`);
    }
    params[key] = entry.slice(eq + 1);
  }
  return Object.freeze(params);
}

/**
 * @param {Record<string, unknown>} opts
 * @returns {Promise<number>}
 */
async function runNodejs(opts) {
  if (typeof opts.eval === "string" && typeof opts.file === "string") {
    process.stderr.write("nodejs: cannot combine -e/--eval with -f/--file\n");
    process.stderr.write(USAGE);
    return 2;
  }

  let scriptParams;
  try {
    scriptParams = buildScriptParams(opts);
  } catch (err) {
    process.stderr.write(`${err instanceof Error ? err.message : String(err)}\n`);
    return 2;
  }

  let source;
  if (typeof opts.file === "string") {
    const absFile = path.resolve(opts.file);
    try {
      source = fs.readFileSync(absFile, "utf8");
    } catch (err) {
      process.stderr.write(
        `nodejs: failed to read script file ${absFile}: ${err instanceof Error ? err.message : String(err)}\n`,
      );
      return 1;
    }
  } else if (typeof opts.eval === "string") {
    source = opts.eval;
  } else {
    source = await readStdin();
  }

  if (source.trim() === "") {
    process.stderr.write("nodejs: empty script\n");
    process.stderr.write(USAGE);
    return 2;
  }

  // Compile before touching the browser so syntax diagnostics do not depend on
  // a running app (native-sdk-lifecycle-requirement.md "Syntax diagnostics").
  let script;
  try {
    script = compileUserScript(source);
  } catch (error) {
    if (error instanceof SyntaxError) {
      process.stderr.write(`${error.message}\n`);
      return 1;
    }
    throw error;
  }

  const resolved = resolveSdk(opts.sdkPath);

  const sockPath = defaultSocketPath(
    typeof opts.serverName === "string" ? opts.serverName : undefined,
  );
  const client = await connectAgentChannel(sockPath);

  // Configure Browseokay-specific runtime isolation and branding before the
  // SDK initializes its ledger and update/page notices.
  if (!process.env.EGO_BROWSER_CLI_BRAND) {
    process.env.EGO_BROWSER_CLI_BRAND = "browseokay";
  }
  if (!process.env.EGO_BROWSER_APP_BRAND) {
    process.env.EGO_BROWSER_APP_BRAND = "Browseokay";
  }
  if (!process.env.EGO_BROWSER_STATE_DIR) {
    process.env.EGO_BROWSER_STATE_DIR = path.join(path.dirname(sockPath), "agent-state");
  }
  if (!process.env.EGO_BROWSER_INSTANCE_ID) {
    try {
      const st = fs.statSync(sockPath);
      process.env.EGO_BROWSER_INSTANCE_ID = `browseokay-${st.ino}-${Math.trunc(st.ctimeMs)}`;
    } catch {
      /* fall back to SDK default when socket stat is unavailable */
    }
  }

  const installed = installEgoBindings(client, {
    currentVersion: HELPER_VERSION,
  });
  const hasPrevParams = Object.prototype.hasOwnProperty.call(globalThis, "params");
  const prevParams = globalThis.params;
  const hasPrevArgs = Object.prototype.hasOwnProperty.call(globalThis, "args");
  const prevArgs = globalThis.args;
  globalThis.params = scriptParams;
  globalThis.args = scriptParams;
  /** @type {Record<string, unknown> | null} */
  let sdk = null;
  let exitCode = 0;
  try {
    sdk = await import(pathToFileURL(resolved.path).href);
    // Importing the SDK already calls installEgoSdk() (src/index.ts); calling it
    // again only re-emits the update notice. Only older builds need the fallback.
    ensureSdkInstalled(sdk);
    await script.runInThisContext({ displayErrors: true });
  } catch (error) {
    writeRuntimeError(error);
    exitCode = 1;
  } finally {
    if (hasPrevParams) {
      globalThis.params = prevParams;
    } else {
      delete globalThis.params;
    }
    if (hasPrevArgs) {
      globalThis.args = prevArgs;
    } else {
      delete globalThis.args;
    }
    try {
      if (sdk && typeof sdk.finalizeAndFlushOutput === "function") {
        await sdk.finalizeAndFlushOutput(process.stdout, exitCode !== 0);
      }
    } catch {
      /* never let status flush mask the script result */
    }
    try {
      if (sdk && typeof sdk.disposeEgoSdk === "function") {
        await sdk.disposeEgoSdk();
      }
    } catch {
      /* the host must not fail teardown because the SDK dispose failed */
    }
    installed.dispose();
    client.close();
  }
  return exitCode;
}

/**
 * @param {unknown} error
 */
function writeRuntimeError(error) {
  process.stderr.write(
    `${error instanceof Error ? error.stack || error.message : String(error)}\n`,
  );
}

/**
 * @param {Record<string, unknown>} opts
 * @returns {number}
 */
function runSkill(opts) {
  const resolved = resolveSdk(opts.sdkPath);
  const guide = resolveSkillGuide(resolved.path, process.platform);
  if (resolved.source !== "bundled") {
    // Contract: one extra line so a developer notices the runtime override.
    process.stdout.write(
      `[browseokay:skill] source=${resolved.source} dir=${path.dirname(guide.path)} (override, not the bundled guide)\n`,
    );
  }
  return writeGuide(guide.path);
}

/**
 * Normalize legacy `ego-browser` copy inside bundled guides to `browseokay`
 * while leaving internal CDP domains (such as `egoAutomated.disable`) untouched.
 * @param {string} text
 * @returns {string}
 */
export function normalizeGuideBrand(text) {
  return text
    .replace(/\[ego-browser:skill\]/g, "[browseokay:skill]")
    .replace(/\bego-browser\b/g, "browseokay");
}

/**
 * Write the bundled guide to stdout with Browseokay CLI naming.
 * @param {string} guidePath
 * @returns {number}
 */
function writeGuide(guidePath) {
  const text = fs.readFileSync(guidePath, "utf8");
  process.stdout.write(normalizeGuideBrand(text));
  return 0;
}

/**
 * @param {string} message
 * @param {boolean} [withUsage]
 * @returns {number}
 */
function usageError(message, withUsage = true) {
  process.stderr.write(`${message}\n`);
  if (withUsage) process.stderr.write(USAGE);
  return 2;
}

/**
 * @param {string[]} positionals
 * @returns {number | null} exit code when the positionals are invalid
 */
function rejectExtraPositionals(command, positionals) {
  if (positionals.length <= 1) return null;
  const extra = positionals.slice(1).join(" ");
  return usageError(`${command}: unexpected argument(s): ${extra}`);
}

async function main() {
  const rawArgv = process.argv.slice(2);
  let leadingServerName;
  let workspaceCmdIdx = -1;
  try {
    for (let i = 0; i < rawArgv.length; i += 1) {
      const a = rawArgv[i];
      if (a === "--server-name" || a === "--ego-server-name") {
        if (i + 1 < rawArgv.length) {
          leadingServerName = validateServerName(rawArgv[i + 1]);
        }
        i += 1;
        continue;
      }
      if (a.startsWith("--server-name=") || a.startsWith("--ego-server-name=")) {
        leadingServerName = validateServerName(a.slice(a.indexOf("=") + 1));
        continue;
      }
      if (a.startsWith("-")) continue;
      if (a === "ntp" || a === "bookmarks" || a === "prefs" || a === "control") {
        workspaceCmdIdx = i;
      } else if (a === "record" || a === "read") {
        workspaceCmdIdx = i;
      }
      break;
    }
  } catch (error) {
    return usageError(error instanceof Error ? error.message : String(error));
  }
  if (workspaceCmdIdx >= 0) {
    const cmdName = rawArgv[workspaceCmdIdx];
    if (cmdName === "record") {
      const { runRecordCommand } = await import("./record-cli.mjs");
      return runRecordCommand(rawArgv.slice(workspaceCmdIdx + 1), {
        defaultSocketPath,
        serverName: leadingServerName,
      });
    }
    if (cmdName === "read") {
      const { runReadCommand } = await import("./read-tab.mjs");
      return runReadCommand(rawArgv.slice(workspaceCmdIdx + 1), {
        defaultSocketPath,
        serverName: leadingServerName,
      });
    }
    const { runWorkspaceCommand } = await import("./workspace-cli.mjs");
    return runWorkspaceCommand(
      rawArgv[workspaceCmdIdx],
      rawArgv.slice(workspaceCmdIdx + 1),
      {
        defaultSocketPath,
        readStdin,
        serverName: leadingServerName,
      },
    );
  }

  let opts;
  try {
    opts = parseArgs(process.argv);
  } catch (error) {
    return usageError(error instanceof Error ? error.message : String(error));
  }

  if (opts.help) {
    printHelp();
    return 0;
  }
  if (opts.version) {
    process.stdout.write(`browseokay ${HELPER_VERSION}\n`);
    return 0;
  }

  const positionals = opts._;
  const command = positionals[0] || "help";

  if (command === "help") {
    if (positionals.length > 1) {
      return usageError(`help: unexpected argument(s): ${positionals.slice(1).join(" ")}`);
    }
    printHelp();
    return 0;
  }
  if (command === "skill") {
    const invalid = rejectExtraPositionals("skill", positionals);
    if (invalid !== null) return invalid;
    return runSkill(opts);
  }
  if (command === "nodejs") {
    const invalid = rejectExtraPositionals("nodejs", positionals);
    if (invalid !== null) return invalid;
    return runNodejs(opts);
  }
  if (command === "import") {
    const sub = positionals[1];
    if (sub === "list") {
      const sources = listImportSources();
      if (sources.length === 0) {
        process.stdout.write("No importable browser profiles found.\n");
        return 0;
      }
      for (const s of sources) {
        const flags = [
          s.hasBookmarks ? "bookmarks" : null,
          s.hasHistory ? "history" : null,
        ].filter(Boolean).join(",");
        process.stdout.write(
          `${s.browser}\t${s.profileDir}\t${s.profileName}${flags ? `\t[${flags}]` : ""}\n`,
        );
      }
      return 0;
    }
    if (sub !== undefined) {
      return usageError(`import: unexpected subcommand: ${sub}`);
    }
    if (!opts.browser) {
      return usageError("import: --browser <chrome|edge|brave|arc> is required");
    }
    const res = importBrowserProfile({
      browser: opts.browser,
      profile: opts.profile,
      targetUserDataDir: opts.targetDir,
    });
    process.stdout.write(
      `Imported ${res.importedBookmarks} bookmark(s) from ${res.browserLabel} (${res.profile}) into ${res.targetProfileDir}\n`,
    );
    return 0;
  }

  process.stderr.write(`Unknown command: ${command}\n`);
  process.stderr.write(USAGE);
  return 2;
}

main()
  .then((code) => {
    process.exitCode = code ?? 0;
  })
  .catch((error) => {
    if (error && typeof error === "object" && typeof error.exitCode === "number") {
      process.stderr.write(`${error.message}\n`);
      process.exitCode = error.exitCode;
      return;
    }
    writeRuntimeError(error);
    process.exitCode = 1;
  });
