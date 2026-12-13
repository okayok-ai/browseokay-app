/**
 * Phase 1 AgentChannel client — Unix domain socket, newline-delimited JSON.
 * Protocol shape matches browseokay-app/docs/agent-channel-design.md §5.2.
 *
 * Faithful agent-facing behavior: methods map 1:1 to ego.*; no redesign.
 * Transport differs from ego lite (UDS JSON vs mach/Mojo) — documented deviation.
 *
 * Failure semantics required by browseokay-agent/docs/native-bindings-api.md:
 *   - request timeout     -> reject with error_code EGO_OPERATION_FAILED
 *   - host disconnect     -> reject every pending request with
 *                            error_code EGO_TASK_HOST_DISCONNECTED
 *   - CDP write on a dead -> throw TypeError EGO_CDP_CHANNEL_UNAVAILABLE
 *     channel
 */

import net from "node:net";
import { EventEmitter } from "node:events";

export const DEFAULT_RPC_TIMEOUT_MS = 30_000;
const RPC_TIMEOUT_ENV_VARS = Object.freeze([
  "BROWSEOKAY_RPC_TIMEOUT_MS",
  "EGO_BROWSER_RESPONSE_TIMEOUT_MS",
]);

/**
 * Reject-style error carrying an ego error_code.
 * @param {string} message
 * @param {string} errorCode
 * @returns {Error}
 */
export function egoChannelError(message, errorCode) {
  const error = new Error(message);
  /** @type {any} */ (error).error_code = errorCode;
  return error;
}

/**
 * TypeError thrown when the native CDP channel is gone (documented behavior of
 * ego.sendCDPMessage when the CDP channel is not connected).
 * @param {string} [message]
 * @returns {TypeError}
 */
export function cdpChannelUnavailableError(
  message = "CDP channel is not connected",
) {
  const error = new TypeError(message);
  /** @type {any} */ (error).error_code = "EGO_CDP_CHANNEL_UNAVAILABLE";
  return error;
}

/**
 * Resolve the RPC timeout. Explicit option > BROWSEOKAY_RPC_TIMEOUT_MS >
 * EGO_BROWSER_RESPONSE_TIMEOUT_MS (upstream env var) > 30s.
 * @param {number | undefined} explicit
 * @param {NodeJS.ProcessEnv} [env]
 * @returns {number}
 */
export function resolveRpcTimeoutMs(explicit, env = process.env) {
  if (typeof explicit === "number" && Number.isFinite(explicit) && explicit > 0) {
    return explicit;
  }
  for (const name of RPC_TIMEOUT_ENV_VARS) {
    const raw = env?.[name];
    if (raw === undefined || raw === "") continue;
    const parsed = Number(raw);
    if (Number.isFinite(parsed) && parsed > 0) return parsed;
  }
  return DEFAULT_RPC_TIMEOUT_MS;
}

/**
 * @param {string} socketPath
 * @param {{ timeoutMs?: number }} [options]
 * @returns {Promise<AgentChannelClient>}
 */
export function connectAgentChannel(socketPath, options = {}) {
  return new Promise((resolve, reject) => {
    const socket = net.createConnection({ path: socketPath });
    const client = new AgentChannelClient(socket, options);

    const onError = (err) => {
      cleanup();
      reject(err);
    };
    const onConnect = () => {
      cleanup();
      resolve(client);
    };
    const cleanup = () => {
      socket.off("error", onError);
      socket.off("connect", onConnect);
    };

    socket.once("error", onError);
    socket.once("connect", onConnect);
  });
}

export class AgentChannelClient extends EventEmitter {
  /**
   * @param {import('node:net').Socket} socket
   * @param {{ timeoutMs?: number }} [options]
   */
  constructor(socket, options = {}) {
    super();
    this._socket = socket;
    this._nextId = 1;
    /** @type {Map<number, { resolve: (value: unknown) => void, reject: (error: Error) => void, timer: NodeJS.Timeout }>} */
    this._pending = new Map();
    this._buffer = "";
    this._closed = false;
    this.timeoutMs = resolveRpcTimeoutMs(options.timeoutMs);

    socket.setEncoding("utf8");
    socket.on("data", (chunk) => this._onData(chunk));
    // Keep a socket error from re-entering the host as an uncaught EventEmitter
    // "error" event: it is surfaced to pending callers through the close path.
    socket.on("error", (err) => {
      this._lastError = err;
      this.emit("channelError", err);
    });
    socket.on("close", () => {
      this._closed = true;
      this._rejectAllPending(
        egoChannelError(
          "Task host disconnected (AgentChannel closed)",
          "EGO_TASK_HOST_DISCONNECTED",
        ),
      );
      this.emit("close");
    });
  }

  /** @returns {boolean} */
  isClosed() {
    return (
      this._closed || this._socket.destroyed || this._socket.writable === false
    );
  }

  /**
   * Call an ego.* method on the browser.
   * @param {string} method
   * @param {unknown[]} [params]
   * @param {{ spaceId?: number | null }} [opts]
   * @returns {Promise<unknown>}
   */
  call(method, params = [], opts = {}) {
    if (this.isClosed()) {
      return Promise.reject(
        egoChannelError(
          "Task host disconnected (AgentChannel closed)",
          "EGO_TASK_HOST_DISCONNECTED",
        ),
      );
    }
    const id = this._nextId++;
    /** @type {Record<string, unknown>} */
    const body = { id, m: method, p: params };
    // Phase 1 transport: JS useTaskSpace stays sync/local (ego-identical).
    // Selected space is attached on each RPC so the browser AgentConnection can
    // apply it without a blocking round-trip (UDS ≠ in-process C++ binding).
    if (opts.spaceId != null) {
      body.space = opts.spaceId;
    }
    const payload = JSON.stringify(body) + "\n";
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        if (!this._pending.has(id)) return;
        this._pending.delete(id);
        reject(
          egoChannelError(
            `RPC timed out after ${this.timeoutMs}ms: ${method}`,
            "EGO_OPERATION_FAILED",
          ),
        );
      }, this.timeoutMs);
      this._pending.set(id, {
        resolve: (value) => {
          clearTimeout(timer);
          resolve(value);
        },
        reject: (error) => {
          clearTimeout(timer);
          reject(error);
        },
        timer,
      });
      try {
        this._socket.write(payload, (err) => {
          if (!err) return;
          const pending = this._pending.get(id);
          if (!pending) return;
          this._pending.delete(id);
          pending.reject(
            egoChannelError(
              `AgentChannel write failed: ${err.message}`,
              "EGO_TASK_HOST_DISCONNECTED",
            ),
          );
        });
      } catch (err) {
        const pending = this._pending.get(id);
        if (!pending) return;
        this._pending.delete(id);
        pending.reject(
          egoChannelError(
            `AgentChannel write failed: ${err instanceof Error ? err.message : String(err)}`,
            "EGO_TASK_HOST_DISCONNECTED",
          ),
        );
      }
    });
  }

  /**
   * Send raw CDP JSON string scoped to selected space (browser assigns space).
   * Match ego sendCDPMessage: fire-and-forget; browser-side failures arrive via
   * push cdpErr. A dead local channel throws TypeError as documented.
   * @param {string} cdpJson
   * @param {number | null} spaceId
   */
  sendCdp(cdpJson, spaceId) {
    if (this.isClosed()) {
      throw cdpChannelUnavailableError(
        "CDP channel is not connected (AgentChannel closed)",
      );
    }
    const msg = { cdp: cdpJson };
    if (spaceId != null) {
      msg.space = spaceId;
    }
    try {
      this._socket.write(JSON.stringify(msg) + "\n", (err) => {
        if (err) {
          this.emit(
            "cdpErr",
            `CDP send failed: ${err.message}`,
            "EGO_CDP_CHANNEL_UNAVAILABLE",
          );
        }
      });
    } catch (err) {
      throw cdpChannelUnavailableError(
        `CDP channel is not connected: ${err instanceof Error ? err.message : String(err)}`,
      );
    }
  }

  close() {
    this._closed = true;
    this._rejectAllPending(
      egoChannelError(
        "Task host disconnected (AgentChannel closed)",
        "EGO_TASK_HOST_DISCONNECTED",
      ),
    );
    this._socket.destroy();
  }

  /** @param {Error} error */
  _rejectAllPending(error) {
    for (const [, pending] of this._pending) {
      clearTimeout(pending.timer);
      pending.reject(error);
    }
    this._pending.clear();
  }

  /** @param {string} chunk */
  _onData(chunk) {
    this._buffer += chunk;
    let idx;
    while ((idx = this._buffer.indexOf("\n")) >= 0) {
      const line = this._buffer.slice(0, idx);
      this._buffer = this._buffer.slice(idx + 1);
      if (!line.trim()) continue;
      let msg;
      try {
        msg = JSON.parse(line);
      } catch {
        this.emit("channelError", new Error(`Invalid AgentChannel JSON: ${line}`));
        continue;
      }
      this._dispatch(msg);
    }
  }

  /** @param {Record<string, unknown>} msg */
  _dispatch(msg) {
    if (typeof msg.id === "number" && this._pending.has(msg.id)) {
      const pending = this._pending.get(msg.id);
      this._pending.delete(msg.id);
      if (Object.prototype.hasOwnProperty.call(msg, "e")) {
        pending.reject(
          typeof msg.e === "object" && msg.e
            ? Object.assign(new Error(String(msg.e.message || msg.e)), msg.e)
            : new Error(String(msg.e)),
        );
      } else {
        pending.resolve(msg.r);
      }
      return;
    }
    if (typeof msg.event === "string") {
      this.emit("event", msg);
      this.emit(msg.event, msg);
      return;
    }
    if (typeof msg.cdp === "string") {
      this.emit("cdp", msg.cdp);
      return;
    }
    if (Array.isArray(msg.cdpErr)) {
      this.emit("cdpErr", msg.cdpErr[0], msg.cdpErr[1]);
      return;
    }
  }
}
