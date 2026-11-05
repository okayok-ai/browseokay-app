/**
 * Compile the heredoc / -e user script and report syntax failures the way the
 * embedded SDK host must (browseokay-agent/docs/native-sdk-lifecycle-requirement.md
 * "Syntax diagnostics"): message, one-based line and column, source line, caret.
 *
 * The host wraps the script in an async IIFE so top-level `await` works, which
 * shifts every line by one; `lineOffset` removes that wrapper offset.
 */

import vm from "node:vm";

export const USER_SCRIPT_FILENAME = "browseokay-browser-user-script.js";
export const WRAPPER_LINE_OFFSET = 1;

const VM_DEFAULT_LOADER_WARNING = "USE_MAIN_CONTEXT_DEFAULT_LOADER";
let warningFilterInstalled = false;

/**
 * Node emits an ExperimentalWarning the first time a vm.Script is created with
 * USE_MAIN_CONTEXT_DEFAULT_LOADER. The upstream real-browser E2E wrapper imports
 * node built-ins with dynamic `import()`, so the hook is required; the warning is
 * not useful to CLI users and would pollute stderr that agents parse. Keep the
 * default printer for every other warning.
 */
function suppressVmDefaultLoaderWarning() {
  if (warningFilterInstalled) return;
  warningFilterInstalled = true;
  // Node keeps its default warning printer as a regular 'warning' listener, so
  // adding another listener would print the warning twice. Drop the default
  // printer and re-print everything except the vm loader experimental warning.
  process.removeAllListeners("warning");
  process.on("warning", (warning) => {
    const message = warning && typeof warning.message === "string" ? warning.message : "";
    if (message.includes(VM_DEFAULT_LOADER_WARNING)) return;
    const name = (warning && warning.name) || "Warning";
    process.stderr.write(`(node:${process.pid}) ${name}: ${message}\n`);
    if (warning && warning.stack) process.stderr.write(`${warning.stack}\n`);
  });
}

/**
 * @param {string} source
 * @returns {string}
 */
export function wrapUserSource(source) {
  return `(async () => {\n${source}\n})()`;
}

/**
 * Compile a user script. Throws a SyntaxError whose message contains
 * "line N, column M", the offending source line and a caret, plus
 * `line` / `column` / `sourceLine` fields when V8 exposes a location.
 *
 * User scripts may use dynamic `import()`: the upstream real-browser E2E source
 * wrapper starts with `await import("node:fs/promises")`, so the script needs
 * the main-context default loader (vm.constants.USE_MAIN_CONTEXT_DEFAULT_LOADER,
 * Node >= 22). Without it V8 throws ERR_VM_DYNAMIC_IMPORT_CALLBACK_MISSING.
 *
 * @param {string} source
 * @param {{ filename?: string }} [options]
 * @returns {import("node:vm").Script}
 */
export function compileUserScript(source, options = {}) {
  const filename = options.filename || USER_SCRIPT_FILENAME;
  const wrapped = wrapUserSource(String(source));
  /** @type {Record<string, unknown>} */
  const scriptOptions = { filename };
  const defaultLoader = vm.constants?.USE_MAIN_CONTEXT_DEFAULT_LOADER;
  if (defaultLoader !== undefined) {
    // Resolve dynamic imports against the host module graph (Node built-ins,
    // bare specifiers and file URLs), exactly like `ego-browser nodejs`.
    scriptOptions.importModuleDynamically = defaultLoader;
    suppressVmDefaultLoaderWarning();
  }
  try {
    return new vm.Script(wrapped, scriptOptions);
  } catch (error) {
    throw enhanceSyntaxError(error, String(source), filename);
  }
}

/**
 * @param {unknown} error
 * @param {string} source
 * @param {string} filename
 * @returns {Error}
 */
function enhanceSyntaxError(error, source, filename) {
  if (!(error instanceof SyntaxError)) return /** @type {Error} */ (error);
  const location = locateSyntaxError(error, filename);
  if (!location) return error;

  const sourceLine =
    location.line > 0
      ? String(source).split(/\r?\n/)[location.line - 1] ?? ""
      : "";
  const header = `Browser script syntax error at line ${location.line}, column ${location.column}: ${error.message}`;
  const caretPad =
    " ".repeat(String(location.line).length + 3 + Math.max(0, location.column - 1));
  const enhanced = new SyntaxError(
    `${header}\n${location.line} | ${sourceLine}\n${caretPad}^`,
  );
  enhanced.cause = error;
  /** @type {any} */ (enhanced).line = location.line;
  /** @type {any} */ (enhanced).column = location.column;
  /** @type {any} */ (enhanced).sourceLine = sourceLine;
  return enhanced;
}

/**
 * Recover the location from the V8 compile error stack. V8 renders:
 *
 *   <filename>:<wrapped line>
 *   <offending source line>
 *   <spaces>^
 *   SyntaxError: ...
 *
 * @param {SyntaxError} error
 * @param {string} filename
 * @returns {{ line: number, column: number } | null}
 */
function locateSyntaxError(error, filename) {
  const stack = String(error.stack || "");
  const lines = stack.split("\n");
  if (lines.length < 2) return null;

  const locationLine = lines[0];
  const separator = locationLine.lastIndexOf(":");
  if (separator < 0) return null;
  const reportedLine = Number(locationLine.slice(separator + 1));
  if (!Number.isInteger(reportedLine) || reportedLine <= 0) return null;

  // Keep the location inside the user script. Anything else means the failure
  // is not in the wrapped user source (or V8 changed its stack format).
  const userLine = reportedLine - WRAPPER_LINE_OFFSET;
  if (userLine < 1) return null;

  let column = 1;
  for (let i = 1; i < Math.min(lines.length, 8); i += 1) {
    const caret = /^(\s*)\^/.exec(lines[i]);
    if (caret) {
      column = caret[1].length + 1;
      break;
    }
  }
  return { line: userLine, column };
}
