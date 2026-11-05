/**
 * SDK discovery for the Browseokay browser helper.
 *
 * The upstream ego-browser entry Skill calls `ego-browser nodejs` and
 * `ego-browser skill` without any flag, so the helper must find the SDK bundle
 * by itself. Resolution order (documented contract, see
 * browseokay-agent/docs/ego-browser-skill-command.md and
 * browseokay-agent/docs/local-runtime-development.md):
 *
 *   1. --sdk-path <index.js>            (explicit override, source=sdk-path)
 *   2. BROWSEOKAY_SDK_PATH              (developer override, source=debug-sdk)
 *   3. payload next to / above the helper directory
 *      (source=bundled, no source line is printed by `skill`)
 *
 * The same resolver feeds `nodejs` and `skill` so the guide and the runtime can
 * never come from different builds.
 *
 * This module has no dependency on the channel or on Node internals beyond
 * node:fs/node:path so it can be unit tested directly.
 */

import fs from "node:fs";
import path from "node:path";

/**
 * Candidate bundle locations, relative to the directory that contains
 * `browseokay-browser` / `cli.mjs`.
 *
 * App bundle layout (see browseokay-app/scripts/package-app.sh):
 *   Contents/Helpers/browseokay-agent/{node,browseokay-browser,cli.mjs,...}
 *   Contents/Resources/browseokay-agent/index.js
 * Source checkout layouts:
 *   <app>/helper/dist/out/index.js
 *   <app>/../browseokay-agent/package/ego-browser/dist/out/index.js
 */
export const SDK_RELATIVE_CANDIDATES = Object.freeze([
  "dist/out/index.js",
  "index.js",
  "../dist/out/index.js",
  "../Resources/browseokay-agent/index.js",
  "../../Resources/browseokay-agent/index.js",
  "Resources/browseokay-agent/index.js",
  "../../package/ego-browser/dist/out/index.js",
  "../../browseokay-agent/package/ego-browser/dist/out/index.js",
]);

export const SDK_NOT_FOUND_CODE = "EGO_BROWSER_UNAVAILABLE";

/** An SDK bundle could not be located; `tried` is the full list of paths. */
export class SdkNotFoundError extends Error {
  /**
   * @param {string} message
   * @param {string[]} tried
   */
  constructor(message, tried) {
    super(message);
    this.name = "SdkNotFoundError";
    this.error_code = SDK_NOT_FOUND_CODE;
    this.tried = tried;
    this.exitCode = 1;
  }
}

/** A resolved bundle has no usage guide next to it. */
export class SkillGuideNotFoundError extends Error {
  /**
   * @param {string} message
   * @param {string[]} tried
   */
  constructor(message, tried) {
    super(message);
    this.name = "SkillGuideNotFoundError";
    this.tried = tried;
    this.exitCode = 1;
  }
}

/** @param {string} p */
function isFile(p) {
  try {
    return fs.statSync(p).isFile();
  } catch {
    return false;
  }
}

/** @param {string} p */
function isDirectory(p) {
  try {
    return fs.statSync(p).isDirectory();
  } catch {
    return false;
  }
}

/**
 * Expand a path that may point at an SDK directory instead of index.js.
 * Accepts `<dist/out>` and `<package/ego-browser>`-style directories.
 * @param {string} p absolute path
 * @returns {string | null}
 */
function expandSdkPath(p) {
  if (isFile(p)) return p;
  if (!isDirectory(p)) return null;
  for (const rel of ["index.js", "dist/out/index.js"]) {
    const candidate = path.join(p, rel);
    if (isFile(candidate)) return candidate;
  }
  return null;
}

/**
 * Resolve the SDK bundle path.
 *
 * @param {object} options
 * @param {string | undefined} [options.explicitPath] `--sdk-path` value.
 * @param {string | undefined} [options.envPath] `BROWSEOKAY_SDK_PATH` value.
 * @param {string} options.helperDir directory containing cli.mjs / launcher.
 * @param {(p: string) => boolean} [options.exists] injection point for tests.
 * @returns {{ path: string, source: "sdk-path" | "debug-sdk" | "bundled", tried: string[] }}
 */
export function resolveSdkPath(options) {
  const exists = options.exists || isFile;
  const helperDir = path.resolve(options.helperDir);

  const fromOverride = (rawPath, flag) => {
    const absolute = path.resolve(rawPath);
    const expanded = exists(absolute) ? absolute : expandSdkPath(absolute);
    if (expanded) {
      return { path: expanded, source: flag, tried: [absolute] };
    }
    throw new SdkNotFoundError(
      `SDK not found: ${absolute} (from ${flag === "sdk-path" ? "--sdk-path" : "BROWSEOKAY_SDK_PATH"})`,
      [absolute],
    );
  };

  if (options.explicitPath) {
    return fromOverride(String(options.explicitPath), "sdk-path");
  }
  if (options.envPath) {
    return fromOverride(String(options.envPath), "debug-sdk");
  }

  const tried = [];
  for (const relative of SDK_RELATIVE_CANDIDATES) {
    const candidate = path.resolve(helperDir, relative);
    tried.push(candidate);
    if (exists(candidate)) {
      return { path: candidate, source: "bundled", tried };
    }
  }
  throw new SdkNotFoundError(
    `SDK not found. The browser payload (dist/out/index.js) is missing.\nTried:\n${tried
      .map((p) => `  - ${p}`)
      .join("\n")}\nPass --sdk-path <index.js> or set BROWSEOKAY_SDK_PATH.`,
    tried,
  );
}

/**
 * Resolve the usage guide that belongs to the resolved SDK directory.
 * Platform is chosen by the launcher OS, never by the parent shell.
 *
 * @param {string} sdkPath resolved index.js
 * @param {string} [platform] process.platform value
 * @param {(p: string) => boolean} [exists]
 * @returns {{ path: string, tried: string[] }}
 */
export function resolveSkillGuide(sdkPath, platform = process.platform, exists = isFile) {
  const guideDir = path.join(path.dirname(path.resolve(sdkPath)), "ego-browser");
  /** @type {string[]} */
  const names = [];
  if (platform === "darwin") names.push("SKILL.macos.md");
  else if (platform === "win32") names.push("SKILL.windows.md");
  // All-platform fallback for older SDKs and platforms without a dedicated
  // guide (e.g. Linux CI).
  names.push("SKILL.md");

  const tried = names.map((name) => path.join(guideDir, name));
  for (const candidate of tried) {
    if (exists(candidate)) return { path: candidate, tried };
  }
  throw new SkillGuideNotFoundError(
    `No usage guide found for the resolved SDK: ${path.resolve(sdkPath)}\nChecked:\n${tried
      .map((p) => `  - ${p}`)
      .join("\n")}\nThe SDK payload must ship ego-browser/SKILL.md next to index.js.`,
    tried,
  );
}

/**
 * Install the SDK helper surface only when the import did not already do it.
 *
 * The upstream SDK auto-installs on import (`else { installEgoSdk(); }` in
 * src/index.ts). The host only needs the fallback for older builds. Calling
 * installEgoSdk twice is guarded by the SDK itself (EGO_WRAPPED) but still
 * re-emits the update notice, so the helper never calls it twice.
 *
 * @param {Record<string, any>} sdk imported module namespace
 * @param {Record<string, any>} [target] globalThis-like target
 * @returns {boolean} true when this function installed the bindings
 */
export function ensureSdkInstalled(sdk, target = globalThis) {
  if (!sdk || typeof sdk.installEgoSdk !== "function") return false;
  const ego = target && typeof target === "object" ? target.ego : undefined;
  // Import-time install always attaches ego.helpers (see index.ts). Treat that
  // as proof the module already installed itself.
  if (ego && typeof ego === "object" && ego.helpers) return false;
  const marker = Symbol.for("browseokay.helper.sdkInstalled");
  if (target && typeof target === "object" && target[marker]) return false;
  sdk.installEgoSdk(target);
  if (target && typeof target === "object") {
    Object.defineProperty(target, marker, { value: true, configurable: true });
  }
  return true;
}
