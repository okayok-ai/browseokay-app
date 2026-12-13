/**
 * Workspace CLI subcommands for Browseokay:
 *   browseokay ntp ...
 *   browseokay bookmarks ...
 *   browseokay prefs ...
 *
 * Talks to the running browser over AgentChannel (agent.sock) so Chromium's
 * main process updates PrefService / BookmarkModel / ThemeService directly,
 * keeps open UI tabs synchronized, and triggers background cloud sync.
 */

import fs from "node:fs";
import { connectAgentChannel } from "./agent-channel-client.mjs";

const NTP_HELP = `Usage:
  browseokay ntp get [--profile <id>] [--pretty]
  browseokay ntp sites list [--flat] [--profile <id>] [--pretty]
  browseokay ntp sites add --url <url> [--title <title>] [--folder <name>] [--index <n>] [--profile <id>] [--pretty]
  browseokay ntp sites remove (--url <url> | --index <n> | --folder <name>) [--profile <id>] [--pretty]
  browseokay ntp sites group --name <folder> --urls <u1,u2,...> [--profile <id>] [--pretty]
  browseokay ntp sites set (--json <json> | --file <path> | -) [--dedupe] [--profile <id>] [--pretty]
  browseokay ntp config set (--json <json> | --key <k> --value <v>) [--profile <id>] [--pretty]
  browseokay ntp wallpaper set (--json <json> | --dim <0-70> | --blur <0-20>) [--profile <id>] [--pretty]
  browseokay ntp wallpaper clear [--profile <id>] [--pretty]
`;

const BOOKMARKS_HELP = `Usage:
  browseokay bookmarks list [--query <text>] [--parent <id>] [--profile <id>] [--pretty]
  browseokay bookmarks add --title <title> [--url <url>] [--parent <id>] [--index <n>] [--profile <id>] [--pretty]
  browseokay bookmarks update --id <id> [--title <title>] [--url <url>] [--profile <id>] [--pretty]
  browseokay bookmarks move --id <id> [--parent <id>] [--index <n>] [--profile <id>] [--pretty]
  browseokay bookmarks remove --id <id> [--recursive] [--profile <id>] [--pretty]
`;

const PREFS_HELP = `Usage:
  browseokay prefs list [--profile <id>] [--pretty]
  browseokay prefs get [key] [--profile <id>] [--pretty]
  browseokay prefs set <key> <value> [--profile <id>] [--pretty]
`;

const CONTROL_HELP = `Usage:
  browseokay control start [--title <text>] [--status <text>] [--space <id>] [--profile <id>] [--ttl <ms>] [--pretty]
  browseokay control status <text> [--space <id>] [--pretty]
  browseokay control stop [--space <id>] [--profile <id>] [--pretty]
`;

function validateServerName(name) {
  if (!/^[A-Za-z0-9._-]{1,64}$/.test(name)) {
    throw new Error(
      "Invalid server name: expected 1-64 ASCII letters, digits, '-', '_', or '.'",
    );
  }
  return name;
}

export function normalizeSiteUrl(raw) {
  const s = String(raw || "").trim();
  if (!s) return "";
  if (/^[a-zA-Z][a-zA-Z0-9+.-]*:/.test(s)) return s;
  return `https://${s}`;
}

export function inferSiteTitleFromUrl(rawUrl) {
  try {
    const u = new URL(normalizeSiteUrl(rawUrl));
    return u.hostname.replace(/^www\./, "") || rawUrl;
  } catch {
    return String(rawUrl || "");
  }
}

export function isSiteFolder(item) {
  return Boolean(item && item.type === "folder" && Array.isArray(item.children));
}

export function normalizeAndDedupeSites(sites, dedupe = false) {
  if (!Array.isArray(sites)) {
    throw new Error("sites must be an array");
  }
  const seenUrls = new Set();
  const out = [];

  for (const item of sites) {
    if (!item || typeof item !== "object") {
      throw new Error("Each site entry must be an object");
    }
    if (isSiteFolder(item)) {
      const nextChildren = [];
      for (const child of item.children) {
        if (!child || typeof child !== "object") {
          throw new Error("Each folder child must be an object");
        }
        const url = normalizeSiteUrl(child.url);
        if (!url) {
          throw new Error("Folder child is missing 'url'");
        }
        if (dedupe && seenUrls.has(url)) continue;
        seenUrls.add(url);
        nextChildren.push({
          ...child,
          url,
          title: String(child.title || "").trim() || inferSiteTitleFromUrl(url),
        });
      }
      if (dedupe && nextChildren.length === 0) continue;
      out.push({
        ...item,
        type: "folder",
        title: String(item.title || "").trim() || "新建文件夹",
        children: nextChildren,
      });
    } else {
      const url = normalizeSiteUrl(item.url);
      if (!url) {
        throw new Error("Site entry is missing 'url'");
      }
      if (dedupe && seenUrls.has(url)) continue;
      seenUrls.add(url);
      out.push({
        ...item,
        url,
        title: String(item.title || "").trim() || inferSiteTitleFromUrl(url),
      });
    }
  }
  return out;
}

function parseWorkspaceArgs(argv, initialServerName) {
  const positionals = [];
  const flags = {
    serverName: initialServerName,
    pretty: false,
    flat: false,
    dedupe: false,
    recursive: false,
    help: false,
  };
  const valueFlags = new Set([
    "profile",
    "url",
    "urls",
    "title",
    "status",
    "space",
    "ttl",
    "folder",
    "name",
    "index",
    "json",
    "file",
    "key",
    "value",
    "dim",
    "blur",
    "query",
    "parent",
    "id",
    "server-name",
    "ego-server-name",
  ]);
  const boolFlags = new Set(["pretty", "flat", "dedupe", "recursive"]);

  for (let i = 0; i < argv.length; i += 1) {
    const arg = argv[i];
    if (arg === "-h" || arg === "--help") {
      flags.help = true;
    } else if (arg === "-") {
      flags.stdin = true;
    } else if (arg.startsWith("--")) {
      const eq = arg.indexOf("=");
      const rawName = eq >= 0 ? arg.slice(2, eq) : arg.slice(2);
      const inlineVal = eq >= 0 ? arg.slice(eq + 1) : undefined;
      if (boolFlags.has(rawName) && inlineVal === undefined) {
        flags[rawName] = true;
      } else if (valueFlags.has(rawName)) {
        const val = inlineVal !== undefined ? inlineVal : argv[++i];
        if (val === undefined) {
          throw new Error(`Missing value for --${rawName}`);
        }
        if (rawName === "server-name" || rawName === "ego-server-name") {
          flags.serverName = validateServerName(val);
        } else {
          flags[rawName] = val;
        }
      } else {
        throw new Error(`Unknown option: --${rawName}`);
      }
    } else if (arg.startsWith("-")) {
      throw new Error(`Unknown option: ${arg}`);
    } else {
      positionals.push(arg);
    }
  }
  return { positionals, flags };
}

function parseScalarValue(raw) {
  if (raw === "true") return true;
  if (raw === "false") return false;
  if (raw === "null") return null;
  if (/^-?\d+(\.\d+)?$/.test(raw)) return Number(raw);
  if (
    (raw.startsWith("{") && raw.endsWith("}")) ||
    (raw.startsWith("[") && raw.endsWith("]"))
  ) {
    try {
      return JSON.parse(raw);
    } catch {
      return raw;
    }
  }
  return raw;
}

function parseJsonSource(flags, readStdin) {
  if (typeof flags.json === "string") {
    return JSON.parse(flags.json);
  }
  if (typeof flags.file === "string") {
    return JSON.parse(fs.readFileSync(flags.file, "utf8"));
  }
  if (flags.stdin) {
    return readStdin().then((text) => JSON.parse(text));
  }
  throw new Error("Expected --json <json>, --file <path>, or '-' (stdin)");
}

function writeJson(data, pretty) {
  process.stdout.write(
    `${JSON.stringify(data, null, pretty ? 2 : 0)}\n`,
  );
}

function profileOpts(flags) {
  return flags.profile ? [{ profileId: flags.profile }] : [];
}

async function callRpc(client, method, params, spaceId = null) {
  const res = await client.call(method, params, { spaceId });
  if (res && typeof res === "object" && "error" in res) {
    const err = new Error(String(res.error));
    if ("error_code" in res) {
      err.code = String(res.error_code);
    }
    throw err;
  }
  return res;
}

async function handleNtpCommand(client, positionals, flags, readStdin) {
  const sub = positionals[0] || "get";
  if (sub === "get") {
    const res = await callRpc(client, "ntpGetState", profileOpts(flags));
    writeJson(res, flags.pretty);
    return 0;
  }

  if (sub === "sites") {
    const action = positionals[1] || "list";
    const cur = await callRpc(client, "ntpGetState", profileOpts(flags));
    const currentSites = Array.isArray(cur?.state?.sites) ? cur.state.sites : [];

    if (action === "list") {
      if (flags.flat) {
        const flat = [];
        for (const item of currentSites) {
          if (isSiteFolder(item)) {
            for (const c of item.children) {
              flat.push({ ...c, folder: item.title });
            }
          } else {
            flat.push(item);
          }
        }
        writeJson({ ok: true, profileId: cur.profileId, sites: flat }, flags.pretty);
      } else {
        writeJson({ ok: true, profileId: cur.profileId, sites: currentSites }, flags.pretty);
      }
      return 0;
    }

    if (action === "add") {
      const url = normalizeSiteUrl(flags.url);
      if (!url) {
        throw new Error("ntp sites add requires --url <url>");
      }
      const site = {
        title: String(flags.title || "").trim() || inferSiteTitleFromUrl(url),
        url,
      };
      const next = currentSites.map((s) =>
        isSiteFolder(s) ? { ...s, children: [...s.children] } : { ...s },
      );
      if (flags.folder) {
        const folderName = String(flags.folder).trim();
        let folder = next.find(
          (s) => isSiteFolder(s) && s.title === folderName,
        );
        if (!folder) {
          folder = { type: "folder", title: folderName, children: [] };
          next.push(folder);
        }
        const idx =
          flags.index !== undefined
            ? Math.max(0, Math.min(folder.children.length, Number(flags.index)))
            : folder.children.length;
        folder.children.splice(idx, 0, site);
      } else {
        const idx =
          flags.index !== undefined
            ? Math.max(0, Math.min(next.length, Number(flags.index)))
            : next.length;
        next.splice(idx, 0, site);
      }
      const saved = await callRpc(client, "ntpSaveState", [
        { sites: next },
        ...profileOpts(flags),
      ]);
      writeJson(saved, flags.pretty);
      return 0;
    }

    if (action === "remove") {
      let next = currentSites.map((s) =>
        isSiteFolder(s) ? { ...s, children: [...s.children] } : { ...s },
      );
      if (flags.folder) {
        next = next.filter(
          (s) => !(isSiteFolder(s) && s.title === String(flags.folder)),
        );
      } else if (flags.url) {
        const target = normalizeSiteUrl(flags.url);
        next = next
          .map((s) => {
            if (isSiteFolder(s)) {
              const children = s.children.filter(
                (c) => normalizeSiteUrl(c.url) !== target,
              );
              return children.length > 0 ? { ...s, children } : null;
            }
            return normalizeSiteUrl(s.url) === target ? null : s;
          })
          .filter(Boolean);
      } else if (flags.index !== undefined) {
        const idx = Number(flags.index);
        if (!Number.isInteger(idx) || idx < 0 || idx >= next.length) {
          throw new Error(`Invalid site index: ${flags.index}`);
        }
        next.splice(idx, 1);
      } else {
        throw new Error(
          "ntp sites remove requires --url <url>, --index <n>, or --folder <name>",
        );
      }
      const saved = await callRpc(client, "ntpSaveState", [
        { sites: next },
        ...profileOpts(flags),
      ]);
      writeJson(saved, flags.pretty);
      return 0;
    }

    if (action === "group") {
      const folderName = String(flags.name || flags.folder || "").trim();
      const rawUrls = String(flags.urls || "")
        .split(",")
        .map((u) => normalizeSiteUrl(u))
        .filter(Boolean);
      if (!folderName || rawUrls.length === 0) {
        throw new Error(
          "ntp sites group requires --name <folder> and --urls <u1,u2,...>",
        );
      }
      const targetSet = new Set(rawUrls);
      const moved = [];
      const next = [];
      for (const item of currentSites) {
        if (!isSiteFolder(item) && targetSet.has(normalizeSiteUrl(item.url))) {
          moved.push(item);
        } else {
          next.push(
            isSiteFolder(item)
              ? { ...item, children: [...item.children] }
              : { ...item },
          );
        }
      }
      if (moved.length === 0) {
        throw new Error("No matching top-level sites found for --urls");
      }
      let folder = next.find((s) => isSiteFolder(s) && s.title === folderName);
      if (!folder) {
        folder = { type: "folder", title: folderName, children: [] };
        next.push(folder);
      }
      folder.children.push(...moved);
      const saved = await callRpc(client, "ntpSaveState", [
        { sites: next },
        ...profileOpts(flags),
      ]);
      writeJson(saved, flags.pretty);
      return 0;
    }

    if (action === "set") {
      const raw = await parseJsonSource(flags, readStdin);
      const sitesArray = Array.isArray(raw) ? raw : raw?.sites;
      const cleaned = normalizeAndDedupeSites(sitesArray, Boolean(flags.dedupe));
      const saved = await callRpc(client, "ntpSaveState", [
        { sites: cleaned },
        ...profileOpts(flags),
      ]);
      writeJson(saved, flags.pretty);
      return 0;
    }

    throw new Error(`Unknown ntp sites action: ${action}`);
  }

  if (sub === "config") {
    const action = positionals[1];
    if (action !== "set") {
      throw new Error("Expected 'browseokay ntp config set ...'");
    }
    let patch;
    if (flags.key !== undefined) {
      if (flags.value === undefined) {
        throw new Error("ntp config set --key <k> requires --value <v>");
      }
      patch = { [flags.key]: parseScalarValue(flags.value) };
    } else {
      patch = await parseJsonSource(flags, readStdin);
      if (!patch || typeof patch !== "object" || Array.isArray(patch)) {
        throw new Error("ntp config set expects an object");
      }
    }
    const saved = await callRpc(client, "ntpSaveState", [
      { config: patch },
      ...profileOpts(flags),
    ]);
    writeJson(saved, flags.pretty);
    return 0;
  }

  if (sub === "wallpaper") {
    const action = positionals[1];
    if (action === "clear") {
      const saved = await callRpc(client, "ntpSaveState", [
        { wallpaper: null },
        ...profileOpts(flags),
      ]);
      writeJson(saved, flags.pretty);
      return 0;
    }
    if (action === "set") {
      const patch = {};
      if (flags.dim !== undefined) patch.dim = Number(flags.dim);
      if (flags.blur !== undefined) patch.blur = Number(flags.blur);
      if (flags.json !== undefined || flags.file !== undefined || flags.stdin) {
        patch.wallpaper = await parseJsonSource(flags, readStdin);
      }
      if (Object.keys(patch).length === 0) {
        throw new Error(
          "ntp wallpaper set expects --json/--file/-, --dim <n>, or --blur <n>",
        );
      }
      const saved = await callRpc(client, "ntpSaveState", [
        patch,
        ...profileOpts(flags),
      ]);
      writeJson(saved, flags.pretty);
      return 0;
    }
    throw new Error(`Unknown ntp wallpaper action: ${action || "(missing)"}`);
  }

  throw new Error(`Unknown ntp subcommand: ${sub}`);
}

async function handleBookmarksCommand(client, positionals, flags) {
  const sub = positionals[0] || "list";
  if (sub === "list") {
    const opts = {};
    if (flags.profile) opts.profileId = flags.profile;
    if (flags.query) opts.query = flags.query;
    if (flags.parent) opts.parentId = flags.parent;
    const res = await callRpc(
      client,
      "bookmarksList",
      Object.keys(opts).length > 0 ? [opts] : [],
    );
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "add") {
    if (!flags.title) {
      throw new Error("bookmarks add requires --title <title>");
    }
    const entry = { title: flags.title };
    if (flags.url !== undefined) entry.url = normalizeSiteUrl(flags.url);
    if (flags.parent !== undefined) entry.parentId = flags.parent;
    if (flags.index !== undefined) entry.index = Number(flags.index);
    const res = await callRpc(client, "bookmarksAdd", [
      entry,
      ...profileOpts(flags),
    ]);
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "update") {
    if (!flags.id) {
      throw new Error("bookmarks update requires --id <id>");
    }
    const patch = { id: flags.id };
    if (flags.title !== undefined) patch.title = flags.title;
    if (flags.url !== undefined) patch.url = normalizeSiteUrl(flags.url);
    const res = await callRpc(client, "bookmarksUpdate", [
      patch,
      ...profileOpts(flags),
    ]);
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "move") {
    if (!flags.id) {
      throw new Error("bookmarks move requires --id <id>");
    }
    const spec = { id: flags.id };
    if (flags.parent !== undefined) spec.parentId = flags.parent;
    if (flags.index !== undefined) spec.index = Number(flags.index);
    const res = await callRpc(client, "bookmarksMove", [
      spec,
      ...profileOpts(flags),
    ]);
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "remove") {
    if (!flags.id) {
      throw new Error("bookmarks remove requires --id <id>");
    }
    const res = await callRpc(client, "bookmarksRemove", [
      { id: flags.id, recursive: Boolean(flags.recursive) },
      ...profileOpts(flags),
    ]);
    writeJson(res, flags.pretty);
    return 0;
  }
  throw new Error(`Unknown bookmarks subcommand: ${sub}`);
}

async function handlePrefsCommand(client, positionals, flags) {
  const sub = positionals[0] || "list";
  if (sub === "list") {
    const res = await callRpc(client, "prefsList", profileOpts(flags));
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "get") {
    const key = positionals[1] || flags.key || null;
    const params = key !== null ? [key, ...profileOpts(flags)] : flags.profile ? [null, { profileId: flags.profile }] : [];
    const res = await callRpc(client, "prefsGet", params);
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "set") {
    const key = positionals[1] ?? flags.key;
    const rawValue = positionals[2] ?? flags.value;
    if (!key || rawValue === undefined) {
      throw new Error("prefs set requires <key> <value>");
    }
    const res = await callRpc(client, "prefsSet", [
      { [key]: parseScalarValue(String(rawValue)) },
      ...profileOpts(flags),
    ]);
    writeJson(res, flags.pretty);
    return 0;
  }
  throw new Error(`Unknown prefs subcommand: ${sub}`);
}

function helpForCommand(command) {
  if (command === "ntp") return NTP_HELP;
  if (command === "bookmarks") return BOOKMARKS_HELP;
  if (command === "control") return CONTROL_HELP;
  return PREFS_HELP;
}

async function handleControlCommand(client, positionals, flags) {
  const sub = positionals[0];
  if (!sub) {
    process.stdout.write(CONTROL_HELP);
    return 0;
  }
  const parseSpaceFlag = () => {
    if (flags.space === undefined) return undefined;
    const n = Number(flags.space);
    if (!Number.isInteger(n) || n <= 0) {
      throw new Error("--space must be a positive integer");
    }
    return n;
  };
  if (sub === "start") {
    const opts = {};
    if (flags.title !== undefined) opts.title = flags.title;
    if (flags.status !== undefined) opts.status = flags.status;
    if (flags.profile !== undefined) opts.profileId = flags.profile;
    const spaceId = parseSpaceFlag();
    if (spaceId !== undefined) opts.spaceId = spaceId;
    if (flags.ttl !== undefined) {
      const ttl = Number(flags.ttl);
      if (!Number.isFinite(ttl) || ttl <= 0) {
        throw new Error("--ttl must be a positive number");
      }
      opts.ttlMs = ttl;
    }
    const res = await callRpc(client, "beginAgentControl", [opts]);
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "status") {
    const text = positionals.slice(1).join(" ") || flags.status;
    if (!text) {
      throw new Error("control status requires <text>");
    }
    const spaceId = parseSpaceFlag() ?? null;
    const res = await callRpc(client, "setAgentTaskState", [text], spaceId);
    writeJson(res, flags.pretty);
    return 0;
  }
  if (sub === "stop") {
    const opts = {};
    if (flags.profile !== undefined) opts.profileId = flags.profile;
    const spaceId = parseSpaceFlag();
    if (spaceId !== undefined) opts.spaceId = spaceId;
    const res = await callRpc(client, "endAgentControl", [opts]);
    writeJson(res, flags.pretty);
    return 0;
  }
  throw new Error(`Unknown control subcommand: ${sub}`);
}

/**
 * Execute `ntp`, `bookmarks`, `prefs`, or `control` workspace CLI command.
 */
export async function runWorkspaceCommand(
  command,
  restArgv,
  { defaultSocketPath, readStdin, serverName },
) {
  let parsed;
  try {
    parsed = parseWorkspaceArgs(restArgv, serverName);
  } catch (err) {
    process.stderr.write(`${err instanceof Error ? err.message : String(err)}\n`);
    process.stderr.write(helpForCommand(command));
    return 2;
  }

  if (parsed.flags.help || (command === "control" && parsed.positionals.length === 0)) {
    process.stdout.write(helpForCommand(command));
    return 0;
  }

  const sockPath = defaultSocketPath(parsed.flags.serverName);
  const client = await connectAgentChannel(sockPath);
  try {
    if (command === "ntp") {
      return await handleNtpCommand(client, parsed.positionals, parsed.flags, readStdin);
    }
    if (command === "bookmarks") {
      return await handleBookmarksCommand(client, parsed.positionals, parsed.flags);
    }
    if (command === "prefs") {
      return await handlePrefsCommand(client, parsed.positionals, parsed.flags);
    }
    if (command === "control") {
      return await handleControlCommand(client, parsed.positionals, parsed.flags);
    }
    throw new Error(`Unsupported workspace command: ${command}`);
  } finally {
    client.close();
  }
}
