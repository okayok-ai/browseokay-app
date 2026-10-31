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
  try {
    fs.unlinkSync(socketPath);
  } catch {
    /* absent */
  }

  /** @type {Map<number, {id:number,name:string,ownership:string,profileId:string}>} */
  const spaces = new Map();
  let nextId = 1;
  /** @type {Map<import('node:net').Socket, number | null>} */
  const selected = new Map();

  const server = net.createServer((socket) => {
    selected.set(socket, null);
    let buf = "";
    socket.setEncoding("utf8");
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
    socket.on("close", () => selected.delete(socket));
  });

  function reply(socket, id, r) {
    socket.write(JSON.stringify({ id, r }) + "\n");
  }

  function replyErr(socket, id, message, error_code) {
    socket.write(
      JSON.stringify({ id, e: { message, error_code } }) + "\n",
    );
  }

  function handleLine(socket, msg) {
    if (typeof msg.cdp === "string") {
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
            createdBy: s.ownership === "agent" ? "agent" : "user",
            ownership: s.ownership,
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
          if (s.name === name && s.ownership === "user") {
            reply(socket, id, {
              error: "Task space name in use",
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
            error: `Task space not found: ${claimId}`,
            error_code: "EGO_TASK_SPACE_NOT_FOUND",
          });
          return;
        }
        space.ownership = "agent";
        if (typeof params[1] === "string" && params[1]) space.name = params[1];
        selected.set(socket, space.id);
        reply(socket, id, {
          id: space.id,
          taskId: space.name,
          name: space.name,
        });
        break;
      }
      case "closeTaskSpace":
      case "completeTaskSpace":
      case "handOffTaskSpace":
      case "takeOverTaskSpace":
      case "setAgentTaskState":
      case "createTab":
      case "listTabs":
      case "animationHighlightMouseToPosition":
      case "snapshot": {
        if (spaceId == null) {
          if (method === "snapshot") {
            replyErr(
              socket,
              id,
              "Task space not selected",
              "EGO_TASK_SPACE_NOT_SELECTED",
            );
          } else {
            reply(socket, id, {
              error: "Task space not selected",
              error_code: "EGO_TASK_SPACE_NOT_SELECTED",
            });
          }
          return;
        }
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
          const s = spaces.get(spaceId);
          if (s) s.ownership = "user";
          reply(socket, id, `${spaceId} task space completed.`);
        } else if (method === "handOffTaskSpace") {
          reply(socket, id, `${spaceId} has been handed off to the user.`);
        } else if (method === "takeOverTaskSpace") {
          reply(socket, id, `${spaceId} has been taken over by the agent.`);
        } else if (method === "setAgentTaskState") {
          reply(socket, id, `${spaceId} state updated.`);
        } else if (method === "animationHighlightMouseToPosition") {
          reply(socket, id, `${spaceId} mouse highlight shown.`);
        }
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
        close: () =>
          new Promise((res) => {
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
