/**
 * Phase 1: install globalThis.ego matching ego lite native bindings contract.
 * Source of truth: browseokay-agent/docs/native-bindings-api.md
 *
 * Process-level useTaskSpace (same as ego) — no Phase-2 multi-connection redesign.
 */

import { invalidArgument, egoRejectError } from "./ego-errors.mjs";

/**
 * @param {import('./agent-channel-client.mjs').AgentChannelClient} client
 * @param {object} [options]
 * @param {string} [options.currentVersion]
 */
export function installEgoBindings(client, options = {}) {
  /** @type {number | null} */
  let selectedSpaceId = null;
  /** @type {((msg: string) => void) | null} */
  let onCdpMessage = null;
  /** @type {((msg: string, code: string) => void) | null} */
  let onSendCdpError = null;

  const bounce = (fn) => {
    if (typeof fn !== "function") return;
    queueMicrotask(() => {
      try {
        fn();
      } catch {
        /* match ego: callback errors must not crash the host */
      }
    });
  };

  client.on("cdp", (json) => {
    const cb = onCdpMessage;
    bounce(() => cb && cb(json));
  });
  client.on("cdpErr", (message, code) => {
    const cb = onSendCdpError;
    bounce(() => cb && cb(String(message), String(code)));
  });

  function requireArity(name, args, expected) {
    if (args.length !== expected) {
      throw invalidArgument(
        `${name}: expected ${expected} argument(s), got ${args.length}`,
      );
    }
  }

  function requireNumber(name, value) {
    if (typeof value !== "number" || Number.isNaN(value)) {
      throw invalidArgument(`${name}: expected number`);
    }
  }

  function requireString(name, value) {
    if (typeof value !== "string") {
      throw invalidArgument(`${name}: expected string`);
    }
  }

  async function call(method, params) {
    return client.call(method, params, { spaceId: selectedSpaceId });
  }

  /** @type {Record<string, unknown>} */
  const ego = {
    getBrowserVersion() {
      requireArity("getBrowserVersion", arguments, 0);
      return call("getBrowserVersion", []);
    },

    useTaskSpace(id) {
      requireArity("useTaskSpace", arguments, 1);
      requireNumber("useTaskSpace", id);
      selectedSpaceId = id;
      return id;
    },

    listProfiles() {
      requireArity("listProfiles", arguments, 0);
      return call("listProfiles", []);
    },

    listTaskSpaces() {
      requireArity("listTaskSpaces", arguments, 0);
      return call("listTaskSpaces", []);
    },

    createTaskSpace(name, profileId) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `createTaskSpace: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      requireString("createTaskSpace", name);
      if (name.length === 0) {
        throw invalidArgument("createTaskSpace: name must be non-empty");
      }
      if (arguments.length === 2) {
        if (
          profileId !== undefined &&
          profileId !== null &&
          typeof profileId !== "string"
        ) {
          throw invalidArgument("createTaskSpace: profileId must be string");
        }
        return call("createTaskSpace", [name, profileId ?? ""]);
      }
      return call("createTaskSpace", [name]);
    },

    claimTaskSpace(id, name) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `claimTaskSpace: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      requireNumber("claimTaskSpace", id);
      if (arguments.length === 2) {
        if (name !== undefined && name !== null && typeof name !== "string") {
          throw invalidArgument("claimTaskSpace: name must be string");
        }
        return call("claimTaskSpace", [id, name]);
      }
      return call("claimTaskSpace", [id]);
    },

    closeTaskSpace() {
      requireArity("closeTaskSpace", arguments, 0);
      return call("closeTaskSpace", []);
    },

    completeTaskSpace() {
      requireArity("completeTaskSpace", arguments, 0);
      return call("completeTaskSpace", []);
    },

    handOffTaskSpace() {
      requireArity("handOffTaskSpace", arguments, 0);
      return call("handOffTaskSpace", []);
    },

    takeOverTaskSpace() {
      requireArity("takeOverTaskSpace", arguments, 0);
      return call("takeOverTaskSpace", []);
    },

    setAgentTaskState(state) {
      requireArity("setAgentTaskState", arguments, 1);
      requireString("setAgentTaskState", state);
      return call("setAgentTaskState", [state]);
    },

    createTab(url) {
      requireArity("createTab", arguments, 1);
      requireString("createTab", url);
      return call("createTab", [url]);
    },

    listTabs() {
      requireArity("listTabs", arguments, 0);
      return call("listTabs", []);
    },

    async snapshot(opts) {
      if (arguments.length > 1) {
        throw invalidArgument(
          `snapshot: expected 0-1 arguments, got ${arguments.length}`,
        );
      }
      try {
        return await call("snapshot", arguments.length === 1 ? [opts] : []);
      } catch (err) {
        if (err && typeof err === "object" && "error_code" in err) {
          throw err;
        }
        const message =
          err instanceof Error ? err.message : String(err ?? "snapshot failed");
        throw egoRejectError(message, "EGO_SNAPSHOT_FAILED");
      }
    },

    animationHighlightMouseToPosition(x, y) {
      requireArity("animationHighlightMouseToPosition", arguments, 2);
      requireNumber("animationHighlightMouseToPosition", x);
      requireNumber("animationHighlightMouseToPosition", y);
      return call("animationHighlightMouseToPosition", [x, y]);
    },

    sendCDPMessage(message) {
      requireArity("sendCDPMessage", arguments, 1);
      requireString("sendCDPMessage", message);
      try {
        client.sendCdp(message, selectedSpaceId);
      } catch (err) {
        const code =
          selectedSpaceId == null
            ? "EGO_TASK_SPACE_NOT_SELECTED"
            : "EGO_CDP_SEND_FAILED";
        const cb = onSendCdpError;
        bounce(() =>
          cb &&
          cb(err instanceof Error ? err.message : String(err), code),
        );
      }
      return undefined;
    },
  };

  Object.defineProperty(ego, "onCDPMessage", {
    configurable: true,
    enumerable: true,
    get() {
      return onCdpMessage;
    },
    set(value) {
      onCdpMessage = typeof value === "function" ? value : null;
    },
  });

  Object.defineProperty(ego, "onSendCDPMessageError", {
    configurable: true,
    enumerable: true,
    get() {
      return onSendCdpError;
    },
    set(value) {
      onSendCdpError = typeof value === "function" ? value : null;
    },
  });

  // Expose version string for debugging only — not part of ego contract surface.
  if (options.currentVersion) {
    Object.defineProperty(ego, "__browseokayHelperVersion", {
      value: options.currentVersion,
      enumerable: false,
    });
  }

  globalThis.ego = ego;
  return {
    ego,
    getSelectedSpaceId: () => selectedSpaceId,
    dispose: () => {
      onCdpMessage = null;
      onSendCdpError = null;
      if (globalThis.ego === ego) {
        delete globalThis.ego;
      }
    },
  };
}
