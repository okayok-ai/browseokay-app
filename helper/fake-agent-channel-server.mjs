/**
 * Phase 1 test double for AgentChannelServer — enough to exercise ego bindings.
 * Not a redesign of browser semantics; minimal faithful responses for unit tests.
 */

import net from "node:net";
import fs from "node:fs";

/**
 * @param {object} [options]
 * @param {string} options.socketPath
 */
export function startFakeAgentChannelServer(options) {
  const socketPath = typeof options === "string" ? options : options.socketPath;
  // Tests use this to hold responses open (timeout / disconnect / pending).
  const responseDelayMs = Number(options?.responseDelayMs) || 0;
  // Methods that are received but never answered (pending-request tests).
  const holdMethods = new Set(options?.holdMethods || []);
  /** @type {Set<import('node:net').Socket>} */
  const sockets = new Set();
  try {
    fs.unlinkSync(socketPath);
  } catch {
    /* absent */
  }

  /**
   * Mirrors SpaceService: ownership is agent|user. userInControl on an
   * agent space is listed as agentDelegatedToUser. status done/failed
   * or ownership user means the agent must claim, not take over.
   * @type {Map<number, {id:number,name:string,ownership:string,profileId:string,userInControl:boolean,reason:string,status:string}>}
   */
  const spaces = new Map();
  let nextId = 1;
  let ntpState = {
    wallpaper: null,
    config: {
      iconSize: 72,
      iconRadius: 22,
      gridColGap: 36,
      gridRowGap: 36,
      pageLoop: true,
      cloudSyncEnabled: true,
      localModifiedAt: 0,
    },
    sites: [
      { title: "Google", url: "https://www.google.com" },
      { title: "GitHub", url: "https://github.com" },
    ],
    dim: 18,
    blur: 0,
    minimalMode: false,
    showClock: true,
    dailyWallpaper: false,
    dailyLastDate: "",
  };
  let nextBookmarkId = 10;
  const bookmarkNodes = new Map([
    ["1", { id: "1", title: "Bookmarks Bar", type: "folder", parentId: "0", index: 0, children: [] }],
    ["2", { id: "2", title: "Other Bookmarks", type: "folder", parentId: "0", index: 1, children: [] }],
  ]);
  const allowlistedPrefs = {
    "appearance.color_scheme": {
      type: "enum(system|light|dark)",
      risk: "green",
      description: "Browser color scheme (system, light, dark)",
      value: "system",
    },
    "browser.show_bookmark_bar": {
      type: "boolean",
      risk: "green",
      description: "Show bookmarks bar below omnibox",
      value: true,
    },
    "session.restore_on_startup": {
      type: "enum_int(1|4|5)",
      risk: "green",
      description: "Startup behavior: 1=last session, 4=specific URLs, 5=New Tab Page",
      value: 5,
    },
  };
  /** @type {Map<import('node:net').Socket, number | null>} */
  const selected = new Map();
  /** @type {Set<import('node:net').Socket>} */
  const eventSubscribers = new Set();

  function activeContextSnapshot() {
    const first = [...spaces.values()][0] || null;
    return {
      connected: true,
      spaceId: first ? first.id : 1,
      spaceName: first ? first.name : "Space 1",
      ownership: first ? listedOwnership(first) : "user",
      url: "chrome://newtab/",
      title: "新标签页",
      tabs: [
        {
          index: 0,
          url: "chrome://newtab/",
          title: "新标签页",
          targetId: "T1",
          active: true,
        },
      ],
    };
  }

  const server = net.createServer((socket) => {
    sockets.add(socket);
    selected.set(socket, null);
    let buf = "";
    socket.setEncoding("utf8");
    if (responseDelayMs > 0) {
      // Hold every server->client frame so tests can exercise timeouts and
      // disconnect-with-pending without changing the handler logic.
      const rawWrite = socket.write.bind(socket);
      /** @type {any} */ (socket).write = (chunk, encoding, callback) => {
        setTimeout(() => {
          if (!socket.destroyed) rawWrite(chunk, encoding, callback);
        }, responseDelayMs);
        return true;
      };
    }
    socket.on("data", (chunk) => {
      buf += chunk;
      let idx;
      while ((idx = buf.indexOf("\n")) >= 0) {
        const line = buf.slice(0, idx);
        buf = buf.slice(idx + 1);
        if (!line.trim()) continue;
        handleLine(socket, JSON.parse(line));
      }
    });
    socket.on("close", () => {
      sockets.delete(socket);
      selected.delete(socket);
      eventSubscribers.delete(socket);
    });
  });

  function reply(socket, id, r) {
    socket.write(JSON.stringify({ id, r }) + "\n");
  }

  function replyErr(socket, id, message, error_code) {
    socket.write(
      JSON.stringify({ id, e: { message, error_code } }) + "\n",
    );
  }

  function listedOwnership(space) {
    if (space.ownership === "agent" && space.userInControl) {
      return "agentDelegatedToUser";
    }
    return space.ownership;
  }

  function isAssigned(space) {
    return (
      !!space &&
      space.ownership === "agent" &&
      space.status !== "done" &&
      space.status !== "failed"
    );
  }

  function notFoundMessage(spaceId) {
    return `Task space ${spaceId} does not exist. Create a new task space, or list the task spaces to reuse an existing one.`;
  }

  function inactiveMessage(spaceId) {
    return `Task space ${spaceId} is not assigned to an agent. Claim this task space before sending commands.`;
  }

  function nameInUseMessage(name) {
    return `A task space named "${name}" already exists. Do not create another task space for the same user task; reuse the existing one.`;
  }

  // Mutating commands. handOff / takeOver use their own checks.
  function guardAgentCommand(socket, requestId, method, spaceId) {
    if (spaceId == null) {
      if (method === "snapshot") {
        replyErr(
          socket,
          requestId,
          "Task space not selected",
          "EGO_TASK_SPACE_NOT_SELECTED",
        );
      } else {
        reply(socket, requestId, {
          error: "Task space not selected",
          error_code: "EGO_TASK_SPACE_NOT_SELECTED",
        });
      }
      return null;
    }
    const space = spaces.get(spaceId);
    if (!space) {
      const message = notFoundMessage(spaceId);
      if (method === "snapshot") {
        replyErr(socket, requestId, message, "EGO_TASK_SPACE_NOT_FOUND");
      } else {
        reply(socket, requestId, {
          error: message,
          error_code: "EGO_TASK_SPACE_NOT_FOUND",
        });
      }
      return null;
    }
    if (space.userInControl && isAssigned(space)) {
      const reason = space.reason || "manual_takeover";
      if (method === "snapshot") {
        replyErr(socket, requestId, reason, "EGO_TASK_SPACE_USER_IN_CONTROL");
      } else {
        reply(socket, requestId, {
          error: reason,
          error_code: "EGO_TASK_SPACE_USER_IN_CONTROL",
        });
      }
      return null;
    }
    if (!isAssigned(space)) {
      const message = inactiveMessage(space.id);
      if (method === "snapshot") {
        replyErr(socket, requestId, message, "EGO_TASK_SPACE_INACTIVE");
      } else {
        reply(socket, requestId, {
          error: message,
          error_code: "EGO_TASK_SPACE_INACTIVE",
        });
      }
      return null;
    }
    return space;
  }

  function handleLine(socket, msg) {
    if (typeof msg.cdp === "string") {
      const selectedId = selected.get(socket);
      const space = selectedId == null ? undefined : spaces.get(selectedId);
      if (selectedId == null) {
        socket.write(
          JSON.stringify({
            cdpErr: ["Task space not selected.", "EGO_TASK_SPACE_NOT_SELECTED"],
          }) + "\n",
        );
        return;
      }
      if (!space) {
        socket.write(
          JSON.stringify({
            cdpErr: [
              "Task space does not exist. Create a new task space, or list the task spaces to reuse an existing one.",
              "EGO_TASK_SPACE_NOT_FOUND",
            ],
          }) + "\n",
        );
        return;
      }
      if (space.userInControl && isAssigned(space)) {
        socket.write(
          JSON.stringify({
            cdpErr: [
              "The task is under user control.",
              "EGO_TASK_SPACE_USER_IN_CONTROL",
            ],
          }) + "\n",
        );
        return;
      }
      if (!isAssigned(space)) {
        socket.write(
          JSON.stringify({
            cdpErr: [
              "Task space is not assigned to an agent. Claim this task space before sending CDP messages.",
              "EGO_TASK_SPACE_INACTIVE",
            ],
          }) + "\n",
        );
        return;
      }
      // Echo a dummy Target.getTargets result event for CDP round-trip tests.
      socket.write(
        JSON.stringify({
          cdp: JSON.stringify({
            method: "Target.targetCreated",
            params: { targetInfo: { targetId: "fake", type: "page" } },
          }),
        }) + "\n",
      );
      return;
    }
    if (typeof msg.id !== "number" || typeof msg.m !== "string") return;
    const id = msg.id;
    const method = msg.m;
    if (holdMethods.has(method)) return;
    const params = Array.isArray(msg.p) ? msg.p : [];
    // Prefer per-request space (from helper useTaskSpace) over create/claim sticky.
    if (typeof msg.space === "number") {
      selected.set(socket, msg.space);
    }
    const spaceId = selected.get(socket);

    switch (method) {
      case "getBrowserVersion":
        reply(socket, id, {
          currentVersion: "0.0.1-fake",
          updateAvailable: false,
        });
        break;
      case "listProfiles":
        reply(socket, id, {
          profiles: [{ id: "Default", name: "Personal", isDefault: true }],
        });
        break;
      case "listTaskSpaces":
        reply(socket, id, {
          taskSpaces: [...spaces.values()].map((s) => ({
            id: s.id,
            taskId: s.name,
            name: s.name,
            createdBy: s.createdBy,
            ownership: listedOwnership(s),
            profileId: s.profileId,
            // Golden ego App 0.6.2.5 includes profileName alongside profileId.
            profileName: s.profileId === "Default" ? "Personal" : s.profileId,
            recentTabTitles: [],
          })),
        });
        break;
      case "createTaskSpace": {
        const name = String(params[0] ?? "");
        for (const s of spaces.values()) {
          if (s.name === name) {
            reply(socket, id, {
              error: nameInUseMessage(name),
              error_code: "EGO_TASK_SPACE_NAME_IN_USE",
            });
            return;
          }
        }
        const space = {
          id: nextId++,
          name,
          ownership: "agent",
          profileId: String(params[1] || "Default"),
          userInControl: false,
          reason: "",
          status: "running",
          createdBy: "agent",
        };
        spaces.set(space.id, space);
        selected.set(socket, space.id);
        reply(socket, id, { id: space.id, taskId: name, name });
        break;
      }
      case "claimTaskSpace": {
        const claimId = Number(params[0]);
        const space = spaces.get(claimId);
        if (!space) {
          reply(socket, id, {
            error: notFoundMessage(claimId),
            error_code: "EGO_TASK_SPACE_NOT_FOUND",
          });
          return;
        }
        space.ownership = "agent";
        space.userInControl = false;
        space.reason = "";
        space.status = "running";
        if (typeof params[1] === "string" && params[1]) space.name = params[1];
        selected.set(socket, space.id);
        reply(socket, id, {
          id: space.id,
          taskId: space.name,
          name: space.name,
        });
        break;
      }
      case "handOffTaskSpace":
      case "takeOverTaskSpace": {
        const space = spaceId == null ? undefined : spaces.get(spaceId);
        if (spaceId == null) {
          reply(socket, id, {
            error: "Task space not selected",
            error_code: "EGO_TASK_SPACE_NOT_SELECTED",
          });
          return;
        }
        if (!space) {
          reply(socket, id, {
            error: notFoundMessage(spaceId),
            error_code: "EGO_TASK_SPACE_NOT_FOUND",
          });
          return;
        }
        if (!isAssigned(space)) {
          reply(socket, id, {
            error: inactiveMessage(space.id),
            error_code: "EGO_TASK_SPACE_INACTIVE",
          });
          return;
        }
        if (method === "handOffTaskSpace") {
          if (!space.userInControl) {
            space.userInControl = true;
            space.reason = "manual_takeover";
          }
          reply(socket, id, `${space.id} has been handed off to the user.`);
        } else {
          space.userInControl = false;
          space.reason = "";
          reply(socket, id, `${space.id} has been taken over by the agent.`);
        }
        break;
      }
      case "closeTaskSpace":
      case "completeTaskSpace":
      case "setAgentTaskState":
      case "createTab":
      case "listTabs":
      case "animationHighlightMouseToPosition":
      case "markTaskSpaceError":
      case "showAgentGesture":
      case "fillTotp":
      case "getTotpCode":
      case "snapshot": {
        const space = guardAgentCommand(socket, id, method, spaceId);
        if (!space) return;
        if (method === "listTabs") {
          reply(socket, id, {
            tabs: [
              {
                index: 0,
                targetId: "T1",
                url: "https://example.com/",
                title: "Example Domain",
                active: true,
              },
            ],
          });
        } else if (method === "createTab") {
          reply(socket, id, { targetId: "T2", url: String(params[0] ?? "") });
        } else if (method === "snapshot") {
          reply(socket, id, {
            content: "root\n  text \"Example Domain\"\n",
            refs: [{ refId: "e1", backendNodeId: 1, role: "text", name: "Example Domain" }],
          });
        } else if (method === "closeTaskSpace") {
          spaces.delete(spaceId);
          selected.set(socket, null);
          reply(socket, id, `${spaceId} task space closed.`);
        } else if (method === "completeTaskSpace") {
          space.ownership = "user";
          space.userInControl = false;
          space.reason = "";
          space.status = "done";
          reply(socket, id, `${spaceId} task space completed.`);
        } else if (method === "markTaskSpaceError") {
          space.ownership = "user";
          space.userInControl = false;
          space.reason = "";
          space.status = "failed";
          reply(socket, id, `${spaceId} task space marked failed.`);
        } else if (method === "setAgentTaskState") {
          reply(socket, id, `${spaceId} state updated.`);
        } else if (method === "animationHighlightMouseToPosition") {
          reply(socket, id, `${spaceId} mouse highlight shown.`);
        } else if (method === "showAgentGesture") {
          reply(socket, id, `${spaceId} agent gesture shown.`);
        } else if (method === "fillTotp" || method === "getTotpCode") {
          const arg = params[0];
          const account =
            typeof arg === "string"
              ? arg
              : arg && typeof arg === "object" && typeof arg.account === "string"
                ? arg.account
                : "fake-user";
          reply(
            socket,
            id,
            method === "fillTotp"
              ? {
                  ok: true,
                  filled: true,
                  issuer: "GitHub",
                  account,
                  domain: "github.com",
                  inputKind: "single",
                }
              : {
                  ok: true,
                  code: "123456",
                  remainingSeconds: 25,
                  issuer: "GitHub",
                  account,
                  domain: "github.com",
                },
          );
        }
        break;
      }
      case "deleteSpaces": {
        const opts = params[0] || {};
        const deleted = [];
        if (Array.isArray(opts.ids)) {
          for (const targetId of opts.ids) {
            if (spaces.delete(targetId)) deleted.push(targetId);
          }
        } else if (opts.scope === "all" || opts.scope === "task") {
          for (const [sid, sp] of [...spaces.entries()]) {
            if (opts.scope === "all" || sp.ownership === "agent") {
              spaces.delete(sid);
              deleted.push(sid);
            }
          }
        }
        reply(socket, id, { deleted });
        break;
      }
      case "ntpGetState":
        reply(socket, id, { ok: true, profileId: "Default", state: ntpState });
        break;
      case "ntpSaveState": {
        const patch = params[0];
        if (!patch || typeof patch !== "object" || Array.isArray(patch)) {
          reply(socket, id, {
            error: "ntpSaveState expects a state patch object",
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        if ("wallpaper" in patch) ntpState.wallpaper = patch.wallpaper;
        if (Array.isArray(patch.sites)) ntpState.sites = patch.sites;
        else if (patch.sites === null) ntpState.sites = [];
        if (patch.config && typeof patch.config === "object") {
          ntpState.config = { ...ntpState.config, ...patch.config };
        }
        if (typeof patch.dim === "number") ntpState.dim = patch.dim;
        if (typeof patch.blur === "number") ntpState.blur = patch.blur;
        ntpState.config.localModifiedAt = Date.now();
        reply(socket, id, { ok: true, profileId: "Default", state: ntpState });
        break;
      }
      case "bookmarksList": {
        const opts = params[0] || {};
        const cloneTree = (nodeId) => {
          const n = bookmarkNodes.get(nodeId);
          if (!n) return null;
          if (n.type === "folder") {
            return {
              ...n,
              children: n.children.map((cid) => cloneTree(cid)).filter(Boolean),
            };
          }
          return { ...n };
        };
        if (opts.query) {
          const q = String(opts.query).toLowerCase();
          const items = [...bookmarkNodes.values()]
            .filter(
              (n) =>
                n.title.toLowerCase().includes(q) ||
                (n.url && n.url.toLowerCase().includes(q)),
            )
            .map(({ children: _c, ...rest }) => rest);
          reply(socket, id, { ok: true, profileId: "Default", items });
        } else if (opts.parentId) {
          const node = cloneTree(String(opts.parentId));
          if (!node || node.type !== "folder") {
            reply(socket, id, {
              error: `Bookmark folder not found: ${opts.parentId}`,
              error_code: "EGO_INVALID_ARGUMENT",
            });
          } else {
            reply(socket, id, { ok: true, profileId: "Default", node });
          }
        } else {
          reply(socket, id, {
            ok: true,
            profileId: "Default",
            roots: { bookmarkBar: cloneTree("1"), other: cloneTree("2") },
          });
        }
        break;
      }
      case "bookmarksAdd": {
        const opts = params[0] || {};
        if (!opts.title) {
          reply(socket, id, {
            error: "'title' is required",
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        const parentId = String(opts.parentId || "1");
        const parent = bookmarkNodes.get(parentId);
        if (!parent || parent.type !== "folder") {
          reply(socket, id, {
            error: `Bookmark parent folder not found: ${parentId}`,
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        const newId = String(nextBookmarkId++);
        const idx =
          typeof opts.index === "number"
            ? Math.max(0, Math.min(parent.children.length, opts.index))
            : parent.children.length;
        const node = {
          id: newId,
          title: opts.title,
          type: opts.url ? "url" : "folder",
          parentId,
          index: idx,
          ...(opts.url ? { url: opts.url } : { children: [] }),
        };
        bookmarkNodes.set(newId, node);
        parent.children.splice(idx, 0, newId);
        const { children: _c, ...summary } = node;
        reply(socket, id, { ok: true, profileId: "Default", node: summary });
        break;
      }
      case "bookmarksUpdate": {
        const opts = params[0] || {};
        const node = bookmarkNodes.get(String(opts.id || ""));
        if (!node || opts.id === "1" || opts.id === "2") {
          reply(socket, id, {
            error: `Editable bookmark not found: ${opts.id}`,
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        if (opts.title !== undefined) node.title = opts.title;
        if (opts.url !== undefined) node.url = opts.url;
        const { children: _c, ...summary } = node;
        reply(socket, id, { ok: true, profileId: "Default", node: summary });
        break;
      }
      case "bookmarksMove": {
        const opts = params[0] || {};
        const node = bookmarkNodes.get(String(opts.id || ""));
        if (!node || opts.id === "1" || opts.id === "2") {
          reply(socket, id, {
            error: `Movable bookmark not found: ${opts.id}`,
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        const targetParentId = String(opts.parentId || node.parentId);
        const targetParent = bookmarkNodes.get(targetParentId);
        if (!targetParent || targetParent.type !== "folder" || targetParentId === node.id) {
          reply(socket, id, {
            error: "Invalid move target",
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        const oldParent = bookmarkNodes.get(node.parentId);
        if (oldParent) {
          oldParent.children = oldParent.children.filter((cid) => cid !== node.id);
        }
        const idx =
          typeof opts.index === "number"
            ? Math.max(0, Math.min(targetParent.children.length, opts.index))
            : targetParent.children.length;
        targetParent.children.splice(idx, 0, node.id);
        node.parentId = targetParentId;
        node.index = idx;
        const { children: _c, ...summary } = node;
        reply(socket, id, { ok: true, profileId: "Default", node: summary });
        break;
      }
      case "bookmarksRemove": {
        const opts = params[0] || {};
        const node = bookmarkNodes.get(String(opts.id || ""));
        if (!node || opts.id === "1" || opts.id === "2") {
          reply(socket, id, {
            error: `Removable bookmark not found: ${opts.id}`,
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        if (node.type === "folder" && node.children.length > 0 && !opts.recursive) {
          reply(socket, id, {
            error: "Folder is not empty; pass recursive: true to remove it",
            error_code: "EGO_INVALID_ARGUMENT",
          });
          break;
        }
        const removeSubtree = (nid) => {
          const cur = bookmarkNodes.get(nid);
          if (!cur) return;
          for (const cid of cur.children || []) removeSubtree(cid);
          bookmarkNodes.delete(nid);
        };
        const parent = bookmarkNodes.get(node.parentId);
        if (parent) {
          parent.children = parent.children.filter((cid) => cid !== node.id);
        }
        removeSubtree(node.id);
        reply(socket, id, { ok: true, profileId: "Default", removedId: String(opts.id) });
        break;
      }
      case "prefsList":
        reply(socket, id, {
          ok: true,
          profileId: "Default",
          prefs: Object.entries(allowlistedPrefs).map(([key, meta]) => ({
            key,
            ...meta,
          })),
        });
        break;
      case "prefsGet": {
        const arg = params[0];
        const keys =
          arg == null
            ? Object.keys(allowlistedPrefs)
            : Array.isArray(arg)
              ? arg
              : [arg];
        const values = {};
        let badKey = null;
        for (const k of keys) {
          if (!(k in allowlistedPrefs)) {
            badKey = k;
            break;
          }
          values[k] = allowlistedPrefs[k].value;
        }
        if (badKey !== null) {
          reply(socket, id, {
            error: `Preference key is not in the agent allowlist: ${badKey}`,
            error_code: "EGO_INVALID_ARGUMENT",
          });
        } else {
          reply(socket, id, { ok: true, profileId: "Default", values });
        }
        break;
      }
      case "prefsSet": {
        const updates = params[0] || {};
        let bad = null;
        for (const [k, v] of Object.entries(updates)) {
          if (!(k in allowlistedPrefs)) {
            bad = `Preference key is not in the agent allowlist: ${k}`;
            break;
          }
          if (
            k === "appearance.color_scheme" &&
            !["system", "light", "dark"].includes(v)
          ) {
            bad = "appearance.color_scheme expects 'system', 'light', or 'dark'";
            break;
          }
          if (k === "session.restore_on_startup" && ![1, 4, 5].includes(v)) {
            bad = "session.restore_on_startup expects integer 1, 4, or 5";
            break;
          }
        }
        if (bad) {
          reply(socket, id, { error: bad, error_code: "EGO_INVALID_ARGUMENT" });
          break;
        }
        const values = {};
        for (const [k, v] of Object.entries(updates)) {
          allowlistedPrefs[k].value = v;
          values[k] = v;
        }
        reply(socket, id, { ok: true, profileId: "Default", values });
        break;
      }
      case "getActiveBrowserContext": {
        reply(socket, id, activeContextSnapshot());
        break;
      }
      case "subscribeBrowserEvents": {
        eventSubscribers.add(socket);
        reply(socket, id, {
          ok: true,
          subscribed: true,
          snapshot: activeContextSnapshot(),
        });
        break;
      }
      case "unsubscribeBrowserEvents": {
        eventSubscribers.delete(socket);
        reply(socket, id, { ok: true, subscribed: false });
        break;
      }
      default:
        reply(socket, id, {
          error: `Unknown method ${method}`,
          error_code: "EGO_OPERATION_FAILED",
        });
    }
  }

  // Sync helper for tests that call useTaskSpace locally then need server selection.
  // Real browser uses ego.useTaskSpace as local-only; task-scoped calls rely on
  // browser process state. Fake server tracks per-socket selection via create/claim.
  // To mirror ego local useTaskSpace for already-created ids, accept a control method:
  server._selectForTests = (socket, id) => selected.set(socket, id);

  return new Promise((resolve, reject) => {
    server.listen(socketPath, () => {
      resolve({
        server,
        socketPath,
        spaces,
        sockets,
        /** Simulate the browser host dying: every open AgentChannel drops. */
        dropConnections: () => {
          for (const socket of sockets) socket.destroy();
        },
        /** Push a browser.contextChanged event to subscribed sockets. */
        pushBrowserEvent: (reason, data = activeContextSnapshot()) => {
          const frame =
            JSON.stringify({
              event: "browser.contextChanged",
              reason,
              ts: Date.now(),
              data,
            }) + "\n";
          for (const socket of eventSubscribers) {
            if (!socket.destroyed) socket.write(frame);
          }
        },
        close: () =>
          new Promise((res) => {
            for (const socket of sockets) socket.destroy();
            server.close(() => {
              try {
                fs.unlinkSync(socketPath);
              } catch {
                /* ignore */
              }
              res();
            });
          }),
      });
    });
    server.on("error", reject);
  });
}
