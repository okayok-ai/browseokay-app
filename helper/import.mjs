/**
 * Browser profile discovery & data import for `browseokay-browser import`.
 * Mirrors ego-browser's CLI surface:
 *   browseokay-browser import list
 *   browseokay-browser import --browser <chrome|edge|brave|arc> [--profile <dir>] [--target-dir <dir>]
 */

import fs from "node:fs";
import os from "node:os";
import path from "node:path";

/** @type {Record<string, { label: string, relPath: string[] }>} */
export const MAC_BROWSERS = {
  chrome: {
    label: "Google Chrome",
    relPath: ["Library", "Application Support", "Google", "Chrome"],
  },
  edge: {
    label: "Microsoft Edge",
    relPath: ["Library", "Application Support", "Microsoft Edge"],
  },
  brave: {
    label: "Brave",
    relPath: ["Library", "Application Support", "BraveSoftware", "Brave-Browser"],
  },
  arc: {
    label: "Arc",
    relPath: ["Library", "Application Support", "Arc", "User Data"],
  },
};

export function defaultBrowseokayUserDataDir(homeDir = os.homedir()) {
  if (process.platform === "darwin") {
    return path.join(homeDir, "Library", "Application Support", "Browseokay");
  }
  return path.join(homeDir, ".browseokay");
}

/**
 * List installed Chromium-family browsers and their profiles on macOS.
 * @param {{ homeDir?: string }} [options]
 */
export function listImportSources(options = {}) {
  const homeDir = options.homeDir || os.homedir();
  /** @type {Array<{ browser: string, browserLabel: string, profileDir: string, profileName: string, userName: string, path: string, hasBookmarks: boolean, hasHistory: boolean }>} */
  const results = [];

  for (const [browser, spec] of Object.entries(MAC_BROWSERS)) {
    const root = path.join(homeDir, ...spec.relPath);
    if (!fs.existsSync(root)) continue;

    let addedAny = false;
    const localStatePath = path.join(root, "Local State");
    if (fs.existsSync(localStatePath)) {
      try {
        const parsed = JSON.parse(fs.readFileSync(localStatePath, "utf8"));
        const infoCache = parsed?.profile?.info_cache;
        if (infoCache && typeof infoCache === "object") {
          for (const [dirName, meta] of Object.entries(infoCache)) {
            const profPath = path.join(root, dirName);
            if (!fs.existsSync(profPath)) continue;
            results.push({
              browser,
              browserLabel: spec.label,
              profileDir: dirName,
              profileName:
                typeof meta?.name === "string" && meta.name.trim()
                  ? meta.name.trim()
                  : dirName,
              userName: typeof meta?.user_name === "string" ? meta.user_name : "",
              path: profPath,
              hasBookmarks: fs.existsSync(path.join(profPath, "Bookmarks")),
              hasHistory: fs.existsSync(path.join(profPath, "History")),
            });
            addedAny = true;
          }
        }
      } catch {
        /* ignore malformed Local State and fall back to Default */
      }
    }

    if (!addedAny) {
      const defPath = path.join(root, "Default");
      if (fs.existsSync(defPath)) {
        results.push({
          browser,
          browserLabel: spec.label,
          profileDir: "Default",
          profileName: "Default",
          userName: "",
          path: defPath,
          hasBookmarks: fs.existsSync(path.join(defPath, "Bookmarks")),
          hasHistory: fs.existsSync(path.join(defPath, "History")),
        });
      }
    }
  }
  return results;
}

function countBookmarkUrls(node) {
  if (!node || typeof node !== "object") return 0;
  if (node.type === "url") return 1;
  if (Array.isArray(node.children)) {
    return node.children.reduce((acc, child) => acc + countBookmarkUrls(child), 0);
  }
  return 0;
}

/**
 * Merge bookmarks from a Chromium Bookmarks JSON into a Browseokay profile directory.
 * Creates an "Imported from <Browser>" folder on the bookmark bar without overwriting existing bookmarks.
 * @param {{ browser: string, profile?: string, homeDir?: string, targetUserDataDir?: string, targetProfile?: string }} opts
 */
export function importBrowserProfile(opts) {
  const browser = String(opts.browser || "").toLowerCase();
  const spec = MAC_BROWSERS[browser];
  if (!spec) {
    throw new Error(
      `Unsupported browser "${opts.browser}". Supported: ${Object.keys(MAC_BROWSERS).join(", ")}`,
    );
  }
  const homeDir = opts.homeDir || os.homedir();
  const profileDir = opts.profile || "Default";
  if (profileDir.includes("..") || profileDir.includes("/") || profileDir.includes("\\")) {
    throw new Error(`Invalid profile directory name: ${profileDir}`);
  }
  const sourceDir = path.join(homeDir, ...spec.relPath, profileDir);
  if (!fs.existsSync(sourceDir)) {
    throw new Error(`Source profile not found: ${sourceDir}`);
  }

  const targetRoot = opts.targetUserDataDir || defaultBrowseokayUserDataDir(homeDir);
  const targetProfileDir = path.join(targetRoot, opts.targetProfile || "Default");
  fs.mkdirSync(targetProfileDir, { recursive: true });

  let importedBookmarks = 0;
  const sourceBookmarksPath = path.join(sourceDir, "Bookmarks");
  const targetBookmarksPath = path.join(targetProfileDir, "Bookmarks");

  if (fs.existsSync(sourceBookmarksPath)) {
    const srcJson = JSON.parse(fs.readFileSync(sourceBookmarksPath, "utf8"));
    let dstJson;
    if (fs.existsSync(targetBookmarksPath)) {
      dstJson = JSON.parse(fs.readFileSync(targetBookmarksPath, "utf8"));
    } else {
      dstJson = {
        checksum: "",
        roots: {
          bookmark_bar: { children: [], name: "Bookmarks bar", type: "folder" },
          other: { children: [], name: "Other bookmarks", type: "folder" },
          synced: { children: [], name: "Mobile bookmarks", type: "folder" },
        },
        version: 1,
      };
    }

    const collected = [];
    for (const key of ["bookmark_bar", "other", "synced"]) {
      const children = srcJson?.roots?.[key]?.children;
      if (Array.isArray(children)) {
        for (const child of children) {
          collected.push(child);
          importedBookmarks += countBookmarkUrls(child);
        }
      }
    }

    if (!dstJson.roots) dstJson.roots = {};
    if (!dstJson.roots.bookmark_bar) {
      dstJson.roots.bookmark_bar = { children: [], name: "Bookmarks bar", type: "folder" };
    }
    if (!Array.isArray(dstJson.roots.bookmark_bar.children)) {
      dstJson.roots.bookmark_bar.children = [];
    }

    const folderName = `Imported from ${spec.label} (${profileDir})`;
    dstJson.roots.bookmark_bar.children.push({
      children: collected,
      date_added: String(Date.now() * 1000),
      date_modified: String(Date.now() * 1000),
      name: folderName,
      type: "folder",
    });

    // Clear checksum so Chromium recomputes it cleanly on load.
    delete dstJson.checksum;
    fs.writeFileSync(targetBookmarksPath, JSON.stringify(dstJson, null, 2));
  }

  return {
    browser,
    browserLabel: spec.label,
    profile: profileDir,
    targetProfileDir,
    importedBookmarks,
  };
}
