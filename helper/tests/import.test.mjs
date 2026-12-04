import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { listImportSources, importBrowserProfile } from "../import.mjs";

function makeFakeHome() {
  const home = fs.mkdtempSync(path.join(os.tmpdir(), "bk-import-"));
  const chromeRoot = path.join(home, "Library", "Application Support", "Google", "Chrome");
  const defaultDir = path.join(chromeRoot, "Default");
  fs.mkdirSync(defaultDir, { recursive: true });
  fs.writeFileSync(
    path.join(chromeRoot, "Local State"),
    JSON.stringify({
      profile: {
        info_cache: {
          Default: { name: "Work", user_name: "alice@example.com" },
        },
      },
    }),
  );
  fs.writeFileSync(
    path.join(defaultDir, "Bookmarks"),
    JSON.stringify({
      version: 1,
      roots: {
        bookmark_bar: {
          type: "folder",
          name: "Bookmarks bar",
          children: [
            { type: "url", name: "Example", url: "https://example.com/" },
            {
              type: "folder",
              name: "Dev",
              children: [
                { type: "url", name: "GitHub", url: "https://github.com/" },
              ],
            },
          ],
        },
        other: { type: "folder", name: "Other", children: [] },
        synced: { type: "folder", name: "Synced", children: [] },
      },
    }),
  );
  return home;
}

test("listImportSources discovers macOS Chrome profiles and bookmarks", () => {
  const home = makeFakeHome();
  try {
    const sources = listImportSources({ homeDir: home });
    assert.equal(sources.length, 1);
    assert.equal(sources[0].browser, "chrome");
    assert.equal(sources[0].profileDir, "Default");
    assert.equal(sources[0].profileName, "Work");
    assert.equal(sources[0].hasBookmarks, true);
  } finally {
    fs.rmSync(home, { recursive: true, force: true });
  }
});

test("importBrowserProfile merges bookmarks without clobbering existing entries", () => {
  const home = makeFakeHome();
  const target = fs.mkdtempSync(path.join(os.tmpdir(), "bk-target-"));
  try {
    const res = importBrowserProfile({
      browser: "chrome",
      profile: "Default",
      homeDir: home,
      targetUserDataDir: target,
    });
    assert.equal(res.importedBookmarks, 2);
    const saved = JSON.parse(
      fs.readFileSync(path.join(target, "Default", "Bookmarks"), "utf8"),
    );
    assert.equal(saved.roots.bookmark_bar.children.length, 1);
    assert.equal(
      saved.roots.bookmark_bar.children[0].name,
      "Imported from Google Chrome (Default)",
    );
  } finally {
    fs.rmSync(home, { recursive: true, force: true });
    fs.rmSync(target, { recursive: true, force: true });
  }
});
