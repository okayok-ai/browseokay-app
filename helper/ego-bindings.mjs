/**
 * Phase 1: install globalThis.ego matching ego lite native bindings contract.
 * Source of truth: browseokay-agent/docs/native-bindings-api.md
 *
 * Process-level useTaskSpace (same as ego) — no Phase-2 multi-connection redesign.
 */

import { invalidArgument } from "./ego-errors.mjs";
import { cdpChannelUnavailableError } from "./agent-channel-client.mjs";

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

  // Native callbacks must be delivered through the Node event loop (a
  // macrotask), not a microtask: scripts rely on being able to await other
  // work first. See native-bindings-api.md "All async callbacks are bounced
  // through the Node event loop before JS is invoked."
  const bounce = (fn) => {
    if (typeof fn !== "function") return;
    setImmediate(() => {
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
  // Channel death rejects pending RPCs; CDP has no pending map, so surface it
  // through the documented local send-failure callback.
  client.on("channelError", () => {
    /* pending requests are rejected by the client's close path */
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

  function callWithAccountHint(method, args) {
    if (args.length > 1) {
      throw invalidArgument(
        `${method}: expected 0-1 arguments, got ${args.length}`,
      );
    }
    const options = args[0];
    if (args.length === 0 || options === undefined) {
      return call(method, []);
    }
    if (typeof options === "string") {
      return call(method, [options]);
    }
    if (!options || typeof options !== "object" || Array.isArray(options)) {
      throw invalidArgument(`${method}: expected string or options object`);
    }
    return call(method, [options]);
  }

  function callWithOptionsObject(method, args) {
    if (args.length > 1) {
      throw invalidArgument(
        `${method}: expected 0-1 arguments, got ${args.length}`,
      );
    }
    const options = args[0];
    if (
      options !== undefined &&
      (!options || typeof options !== "object" || Array.isArray(options))
    ) {
      throw invalidArgument(`${method}: expected options object`);
    }
    return call(method, options !== undefined ? [options] : []);
  }

  /**
   * Shared local CDP failure behaviour. When the caller registered
   * onSendCDPMessageError the failure is reported there (documented path for
   * local send failures); otherwise it is thrown so the caller is not silently
   * failed, matching ego's TypeError for an unavailable channel.
   * @param {string} message
   * @param {string} code
   * @param {Error} error
   */
  function reportCdpSendFailure(message, code, error) {
    const cb = onSendCdpError;
    if (typeof cb === "function") {
      bounce(() => cb(message, code));
      return;
    }
    throw error;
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
        // "profileId is present but not a string" is a TypeError even when the
        // caller passes null/undefined explicitly (native-bindings-api.md).
        if (typeof profileId !== "string") {
          throw invalidArgument("createTaskSpace: profileId must be string");
        }
        return call("createTaskSpace", [name, profileId]);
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

    beginAgentControl() {
      return callWithOptionsObject("beginAgentControl", arguments);
    },

    endAgentControl() {
      return callWithOptionsObject("endAgentControl", arguments);
    },

    beginUserRecording() {
      return callWithOptionsObject("beginUserRecording", arguments);
    },

    endUserRecording() {
      return callWithOptionsObject("endUserRecording", arguments);
    },

    getActiveBrowserContext() {
      return callWithOptionsObject("getActiveBrowserContext", arguments);
    },

    readActiveTab() {
      if (arguments.length > 1) {
        throw invalidArgument(
          `readActiveTab: expected 0-1 arguments, got ${arguments.length}`,
        );
      }
      let opts = {};
      if (arguments.length === 1 && arguments[0] !== undefined) {
        if (typeof arguments[0] !== "object" || arguments[0] === null || Array.isArray(arguments[0])) {
          throw invalidArgument("readActiveTab: expected options object");
        }
        opts = arguments[0];
      }
      return import("./read-tab.mjs").then(({ readActiveTab: read }) => read(client, opts));
    },

    subscribeBrowserEvents() {
      return callWithOptionsObject("subscribeBrowserEvents", arguments);
    },

    unsubscribeBrowserEvents() {
      return callWithOptionsObject("unsubscribeBrowserEvents", arguments);
    },

    onBrowserEvent(callback) {
      if (typeof callback !== "function") {
        throw invalidArgument("onBrowserEvent: expected function callback");
      }
      client.on("event", callback);
      return () => client.off("event", callback);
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
        // Never mask a browser-supplied error_code (e.g.
        // EGO_TASK_HOST_DISCONNECTED) with EGO_SNAPSHOT_FAILED.
        if (err && typeof err === "object" && "error_code" in err) {
          throw err;
        }
        const message =
          err instanceof Error ? err.message : String(err ?? "snapshot failed");
        const wrapped = new Error(message);
        /** @type {any} */ (wrapped).error_code = "EGO_SNAPSHOT_FAILED";
        throw wrapped;
      }
    },

    animationHighlightMouseToPosition(x, y, label) {
      if (arguments.length < 2 || arguments.length > 3) {
        throw invalidArgument(
          `animationHighlightMouseToPosition: expected 2-3 arguments, got ${arguments.length}`,
        );
      }
      requireNumber("animationHighlightMouseToPosition", x);
      requireNumber("animationHighlightMouseToPosition", y);
      if (arguments.length === 3 && label !== undefined) {
        requireString("animationHighlightMouseToPosition", label);
        return call("animationHighlightMouseToPosition", [x, y, label]);
      }
      return call("animationHighlightMouseToPosition", [x, y]);
    },

    markTaskSpaceError(message) {
      requireArity("markTaskSpaceError", arguments, 1);
      requireString("markTaskSpaceError", message);
      return call("markTaskSpaceError", [message]);
    },

    deleteSpaces(options) {
      requireArity("deleteSpaces", arguments, 1);
      if (!options || typeof options !== "object" || Array.isArray(options)) {
        throw invalidArgument("deleteSpaces: expected options object");
      }
      return call("deleteSpaces", [options]);
    },

    showAgentGesture(command) {
      requireArity("showAgentGesture", arguments, 1);
      if (!command || typeof command !== "object" || Array.isArray(command)) {
        throw invalidArgument("showAgentGesture: expected command object");
      }
      return call("showAgentGesture", [command]);
    },

    fillTotp() {
      return callWithAccountHint("fillTotp", arguments);
    },

    getTotpCode() {
      return callWithAccountHint("getTotpCode", arguments);
    },

    ntpGetState(options) {
      if (arguments.length > 1) {
        throw invalidArgument(
          `ntpGetState: expected 0-1 arguments, got ${arguments.length}`,
        );
      }
      return call("ntpGetState", arguments.length === 1 ? [options] : []);
    },

    ntpSaveState(patch, options) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `ntpSaveState: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      if (!patch || typeof patch !== "object" || Array.isArray(patch)) {
        throw invalidArgument("ntpSaveState: expected patch object");
      }
      return call(
        "ntpSaveState",
        arguments.length === 2 ? [patch, options] : [patch],
      );
    },

    bookmarksList(options) {
      if (arguments.length > 1) {
        throw invalidArgument(
          `bookmarksList: expected 0-1 arguments, got ${arguments.length}`,
        );
      }
      return call("bookmarksList", arguments.length === 1 ? [options] : []);
    },

    bookmarksAdd(entry, options) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `bookmarksAdd: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      if (!entry || typeof entry !== "object" || Array.isArray(entry)) {
        throw invalidArgument("bookmarksAdd: expected entry object");
      }
      return call(
        "bookmarksAdd",
        arguments.length === 2 ? [entry, options] : [entry],
      );
    },

    bookmarksUpdate(patch, options) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `bookmarksUpdate: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      if (!patch || typeof patch !== "object" || Array.isArray(patch)) {
        throw invalidArgument("bookmarksUpdate: expected patch object");
      }
      return call(
        "bookmarksUpdate",
        arguments.length === 2 ? [patch, options] : [patch],
      );
    },

    bookmarksMove(spec, options) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `bookmarksMove: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      if (!spec || typeof spec !== "object" || Array.isArray(spec)) {
        throw invalidArgument("bookmarksMove: expected spec object");
      }
      return call(
        "bookmarksMove",
        arguments.length === 2 ? [spec, options] : [spec],
      );
    },

    bookmarksRemove(spec, options) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `bookmarksRemove: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      if (!spec || typeof spec !== "object" || Array.isArray(spec)) {
        throw invalidArgument("bookmarksRemove: expected spec object");
      }
      return call(
        "bookmarksRemove",
        arguments.length === 2 ? [spec, options] : [spec],
      );
    },

    prefsList(options) {
      if (arguments.length > 1) {
        throw invalidArgument(
          `prefsList: expected 0-1 arguments, got ${arguments.length}`,
        );
      }
      return call("prefsList", arguments.length === 1 ? [options] : []);
    },

    prefsGet(keys, options) {
      if (arguments.length > 2) {
        throw invalidArgument(
          `prefsGet: expected 0-2 arguments, got ${arguments.length}`,
        );
      }
      const p = [];
      if (arguments.length >= 1) p.push(keys);
      if (arguments.length === 2) p.push(options);
      return call("prefsGet", p);
    },

    prefsSet(updates, options) {
      if (arguments.length < 1 || arguments.length > 2) {
        throw invalidArgument(
          `prefsSet: expected 1-2 arguments, got ${arguments.length}`,
        );
      }
      if (!updates || typeof updates !== "object" || Array.isArray(updates)) {
        throw invalidArgument("prefsSet: expected key-value object");
      }
      return call(
        "prefsSet",
        arguments.length === 2 ? [updates, options] : [updates],
      );
    },

    sendCDPMessage(message) {
      requireArity("sendCDPMessage", arguments, 1);
      requireString("sendCDPMessage", message);
      try {
        client.sendCdp(message, selectedSpaceId);
      } catch (err) {
        const unavailable =
          err &&
          typeof err === "object" &&
          /** @type {any} */ (err).error_code === "EGO_CDP_CHANNEL_UNAVAILABLE";
        if (unavailable) {
          reportCdpSendFailure(
            err instanceof Error ? err.message : String(err),
            "EGO_CDP_CHANNEL_UNAVAILABLE",
            /** @type {Error} */ (err),
          );
          return undefined;
        }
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
