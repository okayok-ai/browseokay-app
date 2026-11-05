/**
 * SDK discovery + usage-guide resolution:
 *   --sdk-path > BROWSEOKAY_SDK_PATH > bundle next to the helper
 * (browseokay-agent/docs/ego-browser-skill-command.md §1).
 */

import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {
  SDK_RELATIVE_CANDIDATES,
  SdkNotFoundError,
  SkillGuideNotFoundError,
  ensureSdkInstalled,
  resolveSdkPath,
  resolveSkillGuide,
} from "../sdk-resolver.mjs";

function tempDir(prefix = "bk-sdk-") {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}

function touch(file, contents = "export {};\n") {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, contents);
  return file;
}

test("explicit --sdk-path wins over env and bundled candidates", () => {
  const root = tempDir();
  try {
    const bundled = touch(path.join(root, "helper", "dist/out/index.js"));
    const fromEnv = touch(path.join(root, "env", "index.js"));
    const explicit = touch(path.join(root, "explicit", "index.js"));

    const resolved = resolveSdkPath({
      explicitPath: explicit,
      envPath: fromEnv,
      helperDir: path.join(root, "helper"),
    });
    assert.equal(resolved.path, explicit);
    assert.equal(resolved.source, "sdk-path");
    assert.ok(bundled);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("BROWSEOKAY_SDK_PATH wins over bundled candidates", () => {
  const root = tempDir();
  try {
    touch(path.join(root, "helper", "dist/out/index.js"));
    const fromEnv = touch(path.join(root, "env", "index.js"));
    const resolved = resolveSdkPath({
      envPath: fromEnv,
      helperDir: path.join(root, "helper"),
    });
    assert.equal(resolved.path, fromEnv);
    assert.equal(resolved.source, "debug-sdk");
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("bundled lookup walks the documented candidate order", () => {
  const root = tempDir();
  try {
    const helperDir = path.join(root, "app", "helper");
    fs.mkdirSync(helperDir, { recursive: true });
    // The first candidate that exists must win.
    const first = touch(
      path.join(helperDir, SDK_RELATIVE_CANDIDATES[0]),
      "export {};\n",
    );
    touch(path.join(helperDir, SDK_RELATIVE_CANDIDATES[1]), "export {};\n");

    const resolved = resolveSdkPath({ helperDir });
    assert.equal(resolved.path, first);
    assert.equal(resolved.source, "bundled");
    // `tried` stops at the hit and keeps lookup order for diagnostics.
    assert.deepEqual(resolved.tried, [
      path.join(helperDir, SDK_RELATIVE_CANDIDATES[0]),
    ]);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("app-bundle Resources payload is found next to the helper", () => {
  const root = tempDir();
  try {
    // Contents/Helpers/browseokay-agent/{browseokay-browser,cli.mjs,...}
    const helperDir = path.join(root, "Contents", "Helpers", "browseokay-agent");
    fs.mkdirSync(helperDir, { recursive: true });
    const payload = touch(
      path.join(root, "Contents", "Resources", "browseokay-agent", "index.js"),
    );
    const resolved = resolveSdkPath({ helperDir });
    assert.equal(resolved.path, payload);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("missing SDK error lists every path that was tried", () => {
  const root = tempDir();
  try {
    const helperDir = path.join(root, "helper");
    fs.mkdirSync(helperDir, { recursive: true });
    assert.throws(
      () => resolveSdkPath({ helperDir }),
      (error) => {
        assert.ok(error instanceof SdkNotFoundError);
        assert.equal(error.error_code, "EGO_BROWSER_UNAVAILABLE");
        for (const relative of SDK_RELATIVE_CANDIDATES) {
          assert.ok(
            error.message.includes(path.join(helperDir, relative)),
            `missing tried path: ${relative}`,
          );
        }
        assert.match(error.message, /--sdk-path/);
        return true;
      },
    );
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("explicit missing SDK fails instead of falling back", () => {
  const root = tempDir();
  try {
    const helperDir = path.join(root, "helper");
    touch(path.join(helperDir, "dist/out/index.js"));
    assert.throws(
      () =>
        resolveSdkPath({
          explicitPath: path.join(root, "nope", "index.js"),
          helperDir,
        }),
      /SDK not found/,
    );
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("skill guide uses the platform file, then SKILL.md, then fails with paths", () => {
  const root = tempDir();
  try {
    const sdk = touch(path.join(root, "dist", "out", "index.js"));
    const guideDir = path.join(root, "dist", "out", "ego-browser");
    touch(
      path.join(guideDir, "SKILL.macos.md"),
      "[ego-browser:skill] ego-browser usage guide v9.9.9 (macos)\n\n# g\n\n[ego-browser:skill] end of guide v9.9.9\n",
    );
    touch(path.join(guideDir, "SKILL.windows.md"), "windows\n");
    touch(path.join(guideDir, "SKILL.md"), "all\n");

    assert.equal(
      resolveSkillGuide(sdk, "darwin").path,
      path.join(guideDir, "SKILL.macos.md"),
    );
    assert.equal(
      resolveSkillGuide(sdk, "win32").path,
      path.join(guideDir, "SKILL.windows.md"),
    );
    // Linux has no platform guide: fall back to the all-platform file.
    assert.equal(
      resolveSkillGuide(sdk, "linux").path,
      path.join(guideDir, "SKILL.md"),
    );

    fs.rmSync(guideDir, { recursive: true, force: true });
    assert.throws(
      () => resolveSkillGuide(sdk, "darwin"),
      (error) => {
        assert.ok(error instanceof SkillGuideNotFoundError);
        assert.ok(error.message.includes(path.join(guideDir, "SKILL.macos.md")));
        assert.ok(error.message.includes(path.join(guideDir, "SKILL.md")));
        return true;
      },
    );
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("ensureSdkInstalled skips the fallback when import already installed", () => {
  const target = { ego: { helpers: { page: () => {} } } };
  let installs = 0;
  const sdk = {
    installEgoSdk() {
      installs += 1;
    },
  };
  assert.equal(ensureSdkInstalled(sdk, target), false);
  assert.equal(installs, 0);
});

test("ensureSdkInstalled installs once for older SDK builds", () => {
  const target = /** @type {Record<string, any>} */ ({ ego: {} });
  let installs = 0;
  const sdk = {
    installEgoSdk(t) {
      installs += 1;
      t.ego.helpers = {};
    },
  };
  assert.equal(ensureSdkInstalled(sdk, target), true);
  assert.equal(ensureSdkInstalled(sdk, target), false);
  assert.equal(installs, 1);
});
