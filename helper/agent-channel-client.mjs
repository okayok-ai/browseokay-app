/**
 * Phase 1 AgentChannel client — Unix domain socket, newline-delimited JSON.
 * Protocol shape matches browseokay-app/docs/agent-channel-design.md §5.2.
 *
 * Faithful agent-facing behavior: methods map 1:1 to ego.*; no redesign.
 * Transport differs from ego lite (UDS JSON vs mach/Mojo) — documented deviation.
 */

import net from "node:net";
import { EventEmitter } from "node:events";

/**
 * @param {string} socketPath
 * @returns {Promise<AgentChannelClient>}
 */
export function connectAgentChannel(socketPath) {
  return new Promise((resolve, reject) => {
    const socket = net.createConnection({ path: socketPath });
    const client = new AgentChannelClient(socket);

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
  /** @param {import('node:net').Socket} socket */
  constructor(socket) {
    super();
    this._socket = socket;
    this._nextId = 1;
    this._pending = new Map();
    this._buffer = "";
    this._closed = false;

    socket.setEncoding("utf8");
    socket.on("data", (chunk) => this._onData(chunk));
    socket.on("error", (err) => this.emit("error", err));
    socket.on("close", () => {
      this._closed = true;
      for (const [, pending] of this._pending) {
        pending.reject(new Error("AgentChannel closed"));
      }
      this._pending.clear();
      this.emit("close");
    });
  }

  /**
   * Call an ego.* method on the browser.
   * @param {string} method
   * @param {unknown[]} [params]
   * @param {{ spaceId?: number | null }} [opts]
   */
  call(method, params = [], opts = {}) {
    if (this._closed) {
      return Promise.reject(new Error("AgentChannel closed"));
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
      this._pending.set(id, { resolve, reject });
      this._socket.write(payload, (err) => {
        if (err) {
          this._pending.delete(id);
          reject(err);
        }
      });
    });
  }

  /**
   * Send raw CDP JSON string scoped to selected space (browser assigns space).
   * Phase 1: match ego sendCDPMessage — fire-and-forget; errors via push cdpErr.
   * @param {string} cdpJson
   * @param {number | null} spaceId
   */
  sendCdp(cdpJson, spaceId) {
    if (this._closed) {
      throw new Error("AgentChannel closed");
    }
    const msg = { cdp: cdpJson };
    if (spaceId != null) {
      msg.space = spaceId;
    }
    this._socket.write(JSON.stringify(msg) + "\n");
  }

  close() {
    this._closed = true;
    this._socket.destroy();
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
        this.emit("error", new Error(`Invalid AgentChannel JSON: ${line}`));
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
