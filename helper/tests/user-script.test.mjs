/**
 * Script compilation diagnostics required by
 * browseokay-agent/docs/native-sdk-lifecycle-requirement.md "Syntax diagnostics":
 * message + one-based line + column + offending source line + caret.
 */

import test from "node:test";
import assert from "node:assert/strict";
import vm from "node:vm";
import {
  compileUserScript,
  wrapUserSource,
} from "../user-script.mjs";

test("syntax error on user line 4 reports line, column and source line", () => {
  const source = [
    "const a = 1;",
    "const b = 2;",
    "const c = 3;",
    "const d = ;",
  ].join("\n");
  assert.throws(
    () => compileUserScript(source),
    (error) => {
      assert.ok(error instanceof SyntaxError);
      assert.match(error.message, /line 4, column 11/);
      assert.match(error.message, /Unexpected token/);
      assert.match(error.message, /4 \| const d = ;/);
      assert.match(error.message, /\n\s+\^/);
      // Structured fields for hosts that format their own diagnostics.
      assert.equal(error.line, 4);
      assert.equal(error.column, 11);
      assert.equal(error.sourceLine, "const d = ;");
      assert.ok(error.cause instanceof SyntaxError);
      return true;
    },
  );
});

test("syntax error on the first user line is not shifted by the wrapper", () => {
  assert.throws(
    () => compileUserScript("const = 1;\n"),
    (error) => {
      assert.equal(error.line, 1);
      assert.match(error.message, /^Browser script syntax error at line 1, column /);
      assert.match(error.message, /1 \| const = 1;/);
      return true;
    },
  );
});

test("valid script compiles and keeps top-level await support", async () => {
  const script = compileUserScript("const value = await Promise.resolve(41);\nglobalThis.__bk_test_value = value + 1;");
  await script.runInThisContext();
  assert.equal(globalThis.__bk_test_value, 42);
  delete globalThis.__bk_test_value;
});

test("wrapper keeps the source intact after the single prefix line", () => {
  const wrapped = wrapUserSource("line1\nline2");
  assert.equal(wrapped, "(async () => {\nline1\nline2\n})()");
  assert.equal(wrapped.split("\n").length, 4);
  assert.equal(typeof vm.Script, "function");
});

test("user scripts can use dynamic import (upstream E2E wrapper shape)", async () => {
  // browseokay-agent/.../real-browser-e2e/ego-source.mjs starts with
  // `const { readFile, ... } = await import("node:fs/promises");`.
  const script = compileUserScript(
    [
      'const { readFile } = await import("node:fs/promises");',
      'const { join } = await import("node:path");',
      'globalThis.__bk_dynamic_import = [typeof readFile, join("a", "b")];',
    ].join("\n"),
  );
  await script.runInThisContext();
  assert.deepEqual(globalThis.__bk_dynamic_import, ["function", "a/b"]);
  delete globalThis.__bk_dynamic_import;
});
