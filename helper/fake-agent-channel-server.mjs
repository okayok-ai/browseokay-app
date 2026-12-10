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
  const socketPath = options.socketPath;
  // Tests use this to hold responses open (timeout / disconnect / pending).
  const responseDelayMs = Number(options.responseDelayMs) || 0;
  // Methods that are received but never answered (pending-request tests).
  const holdMethods = new Set(options.holdMethods || []);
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
  /** @type {Map<import('node:net').Socket, number | null>} */
  const selected = new Map();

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
