/**
 * Release launcher requirements:
 *   - prefer the bundled Node runtime next to the launcher
 *     (Browseokay.app/Contents/Helpers/browseokay-agent/node)
 *   - fall back to a PATH node for development
 *   - fail with a readable message and exit 127 when neither exists
 */

import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const TESTS_DIR = path.dirname(fileURLToPath(import.meta.url));
const LAUNCHER = path.resolve(TESTS_DIR, "..", "browseokay-browser");

function tempDir() {
  return fs.mkdtempSync(path.join(os.tmpdir(), "bk-launcher-"));
}

function writeExecutable(file, contents) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, contents);
  fs.chmodSync(file, 0o755);
  return file;
}

function makeFakeNode(file, label) {
  return writeExecutable(
    file,
    `#!/bin/sh\necho "${label} $@"\n`,
  );
}

function runLauncher(launcher, args, env) {
  return spawnSync(launcher, args, {
    env,
    encoding: "utf8",
    timeout: 15_000,
  });
}

function baseEnv(extra = {}) {
  return { PATH: "/usr/bin:/bin", HOME: os.homedir(), ...extra };
}

test("launcher prefers the bundled ./node over a PATH node", () => {
  const dir = tempDir();
  try {
    const helperDir = path.join(dir, "browseokay-agent");
    const pathBin = path.join(dir, "pathbin");
    const launcher = writeExecutable(
      path.join(helperDir, "browseokay-browser"),
      fs.readFileSync(LAUNCHER, "utf8"),
    );
    writeExecutable(path.join(helperDir, "node"), '#!/bin/sh\necho "bundled-node $@"\n');
    makeFakeNode(path.join(pathBin, "node"), "path-node");

    const result = runLauncher(launcher, ["skill"], baseEnv({ PATH: `${pathBin}:/usr/bin:/bin` }));
    assert.equal(result.status, 0, result.stderr);
    assert.match(result.stdout, /^bundled-node .*cli\.mjs skill\n$/);
    assert.ok(!result.stdout.includes("path-node"));
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("launcher falls back to a PATH node for development", () => {
  const dir = tempDir();
  try {
    const helperDir = path.join(dir, "browseokay-agent");
    const pathBin = path.join(dir, "pathbin");
    const launcher = writeExecutable(
      path.join(helperDir, "browseokay-browser"),
      fs.readFileSync(LAUNCHER, "utf8"),
    );
    makeFakeNode(path.join(pathBin, "node"), "path-node");

    const result = runLauncher(launcher, ["--version"], baseEnv({ PATH: `${pathBin}:/usr/bin:/bin` }));
    assert.equal(result.status, 0, result.stderr);
    assert.match(result.stdout, /^path-node .*cli\.mjs --version\n$/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("launcher honours BROWSEOKAY_NODE", () => {
  const dir = tempDir();
  try {
    const helperDir = path.join(dir, "browseokay-agent");
    const launcher = writeExecutable(
      path.join(helperDir, "browseokay-browser"),
      fs.readFileSync(LAUNCHER, "utf8"),
    );
    const customNode = makeFakeNode(path.join(dir, "custom-node"), "custom-node");

    const result = runLauncher(
      launcher,
      ["skill"],
      baseEnv({ PATH: "/usr/bin:/bin", BROWSEOKAY_NODE: customNode }),
    );
    assert.equal(result.status, 0, result.stderr);
    assert.match(result.stdout, /^custom-node .*cli\.mjs skill\n$/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("launcher fails clearly with exit 127 when no node is available", () => {
  const dir = tempDir();
  try {
    const helperDir = path.join(dir, "browseokay-agent");
    const launcher = writeExecutable(
      path.join(helperDir, "browseokay-browser"),
      fs.readFileSync(LAUNCHER, "utf8"),
    );

    const result = runLauncher(launcher, ["--version"], baseEnv({ PATH: "/usr/bin:/bin" }));
    assert.equal(result.status, 127);
    assert.match(result.stderr, /no Node\.js runtime found/);
    assert.ok(result.stderr.includes(path.join(helperDir, "node")));
    assert.match(result.stderr, /BROWSEOKAY_NODE/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("the shipped launcher runs the CLI with a development PATH node", () => {
  const result = spawnSync(LAUNCHER, ["--version"], {
    env: baseEnv({ PATH: process.env.PATH || "/usr/bin:/bin" }),
    encoding: "utf8",
    timeout: 15_000,
  });
  assert.equal(result.status, 0, result.stderr);
  assert.match(result.stdout, /^browseokay(?:-browser)? \d/);
});
