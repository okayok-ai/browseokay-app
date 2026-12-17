import net from 'node:net';

const MAX_LISTED_TABS = 20;
const MAX_TITLE_LEN = 120;
const MAX_URL_LEN = 240;

function clipText(value, maxLen) {
  const str = typeof value === 'string' ? value.trim() : '';
  if (!str) return '';
  const singleLine = str.replace(/\s+/g, ' ');
  return singleLine.length > maxLen ? `${singleLine.slice(0, maxLen - 1)}…` : singleLine;
}

function normalizeTab(raw, fallbackIndex) {
  if (!raw || typeof raw !== 'object') return null;
  const index = Number.isInteger(raw.index) ? raw.index : fallbackIndex;
  const url = typeof raw.url === 'string' ? raw.url : '';
  const title = typeof raw.title === 'string' ? raw.title : '';
  const targetId = typeof raw.targetId === 'string' ? raw.targetId : '';
  const active = Boolean(raw.active);
  return { index, url, title, targetId, active };
}

export function normalizeBrowserContext(raw) {
  if (!raw || typeof raw !== 'object') return null;
  const tabs = Array.isArray(raw.tabs)
    ? raw.tabs.map((tab, i) => normalizeTab(tab, i + 1)).filter(Boolean)
    : [];
  const spaceId = Number.isFinite(raw.spaceId) ? Number(raw.spaceId) : null;
  const spaceName = typeof raw.spaceName === 'string' ? raw.spaceName : '';
  const ownership = typeof raw.ownership === 'string' ? raw.ownership : '';
  const activeTab = tabs.find((t) => t.active) || null;
  const url = typeof raw.url === 'string' && raw.url ? raw.url : (activeTab?.url || '');
  const title = typeof raw.title === 'string' && raw.title ? raw.title : (activeTab?.title || '');
  return {
    spaceId,
    spaceName,
    ownership,
    url,
    title,
    tabs,
  };
}

function normalizeSelection(raw, liveContext) {
  if (!raw || typeof raw !== 'object') {
    return { mode: 'follow' };
  }
  const mode = raw.mode === 'pinned' || raw.mode === 'off' ? raw.mode : 'follow';
  if (mode !== 'pinned') {
    return { mode };
  }
  const tabs = Array.isArray(liveContext?.tabs) ? liveContext.tabs : [];
  const requestedTargetId = typeof raw.targetId === 'string' ? raw.targetId : '';
  const requestedUrl = typeof raw.url === 'string' ? raw.url : '';
  const matchedTab =
    (requestedTargetId && tabs.find((t) => t.targetId === requestedTargetId)) ||
    (requestedUrl && tabs.find((t) => t.url === requestedUrl)) ||
    null;
  const targetId = requestedTargetId || matchedTab?.targetId || '';
  const url = matchedTab?.url || requestedUrl;
  const title = (typeof raw.title === 'string' && raw.title) || matchedTab?.title || '';
  const spaceId = Number.isFinite(raw.spaceId)
    ? Number(raw.spaceId)
    : (Number.isFinite(liveContext?.spaceId) ? Number(liveContext.spaceId) : undefined);
  if (!targetId && !url) {
    return { mode: 'follow' };
  }
  return {
    mode: 'pinned',
    targetId,
    url,
    title,
    ...(spaceId !== undefined ? { spaceId } : {}),
  };
}

export class BrowserContextBridge {
  constructor(options = {}) {
    this.sockPath = typeof options.sockPath === 'string' ? options.sockPath.trim() : '';
    this.reconnectBaseMs = Number.isFinite(options.reconnectBaseMs) ? options.reconnectBaseMs : 500;
    this.reconnectMaxMs = Number.isFinite(options.reconnectMaxMs) ? options.reconnectMaxMs : 5000;
    this.logger = options.logger || null;

    this.connected = false;
    this.context = null;
    this.reason = 'init';
    this.updatedAt = 0;
    this.sessionSelections = new Map();
    this.listeners = new Set();

    this.socket = null;
    this.buffer = '';
    this.disposed = false;
    this.reconnectTimer = null;
    this.reconnectAttempt = 0;
    this.nextRpcId = 1;
    this.subscribeRpcId = null;
  }

  start() {
    if (this.disposed || !this.sockPath) return;
    this.#connect();
  }

  dispose() {
    if (this.disposed) return;
    this.disposed = true;
    if (this.reconnectTimer) {
      clearTimeout(this.reconnectTimer);
      this.reconnectTimer = null;
    }
    const sock = this.socket;
    this.socket = null;
    if (sock) {
      try {
        if (sock.writable) {
          const id = this.nextRpcId++;
          sock.write(`${JSON.stringify({ id, m: 'unsubscribeBrowserEvents', p: [] })}\n`);
        }
      } catch {
        // Ignore teardown write errors.
      }
      try {
        sock.destroy();
      } catch {
        // Ignore destroy errors.
      }
    }
    this.connected = false;
    this.listeners.clear();
  }

  getSessionSelection(sessionId) {
    if (typeof sessionId !== 'string' || !sessionId) {
      return { mode: 'follow' };
    }
    return this.sessionSelections.get(sessionId) || { mode: 'follow' };
  }

  setSessionSelection(sessionId, raw) {
    if (typeof sessionId !== 'string' || !sessionId) {
      throw new Error('sessionId must be a non-empty string');
    }
    const normalized = normalizeSelection(raw, this.context);
    if (normalized.mode === 'follow') {
      this.sessionSelections.delete(sessionId);
    } else {
      this.sessionSelections.set(sessionId, normalized);
    }
    this.#emit({ type: 'selection', sessionId, selection: normalized });
    return normalized;
  }

  getSnapshot(sessionId = '') {
    return {
      connected: this.connected,
      context: this.context,
      selection: this.getSessionSelection(sessionId),
      reason: this.reason,
    };
  }

  getEffectiveTab(sessionId = '') {
    if (!this.connected || !this.context) return null;
    const selection = this.getSessionSelection(sessionId);
    if (selection.mode === 'off') return null;

    const ctx = this.context;
    const tabs = Array.isArray(ctx.tabs) ? ctx.tabs : [];
    const activeTab = tabs.find((t) => t.active) || null;
    if (selection.mode === 'pinned') {
      const liveMatch =
        (selection.targetId && tabs.find((t) => t.targetId === selection.targetId)) ||
        (selection.url && tabs.find((t) => t.url === selection.url)) ||
        null;
      return {
        title: clipText(liveMatch?.title || selection.title, MAX_TITLE_LEN) || '(untitled)',
        url: clipText(liveMatch?.url || selection.url, MAX_URL_LEN) || 'about:blank',
        targetId: liveMatch?.targetId || selection.targetId || '',
        spaceId: liveMatch ? ctx.spaceId : (selection.spaceId ?? ctx.spaceId),
        pinned: true,
        otherSpace: !liveMatch && selection.spaceId !== undefined && selection.spaceId !== ctx.spaceId
          ? selection.spaceId
          : null,
      };
    }

    return {
      title: clipText(activeTab?.title || ctx.title, MAX_TITLE_LEN) || '(untitled)',
      url: clipText(activeTab?.url || ctx.url, MAX_URL_LEN) || 'about:blank',
      targetId: activeTab?.targetId || '',
      spaceId: ctx.spaceId,
      pinned: false,
      otherSpace: null,
    };
  }

  onChange(listener) {
    if (typeof listener !== 'function') return () => {};
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }

  formatPromptContext(sessionId = '') {
    if (!this.connected || !this.context) return '';
    const selection = this.getSessionSelection(sessionId);
    if (selection.mode === 'off') return '';

    const ctx = this.context;
    const tabs = Array.isArray(ctx.tabs) ? ctx.tabs : [];
    const activeTab = tabs.find((t) => t.active) || null;
    const activeTitle = clipText(activeTab?.title || ctx.title, MAX_TITLE_LEN) || '(untitled)';
    const activeUrl = clipText(activeTab?.url || ctx.url, MAX_URL_LEN) || 'about:blank';
    const activeTargetId = activeTab?.targetId || '';

    const lines = ['<browser_context>'];
    const spaceParts = [];
    if (ctx.spaceId !== null) spaceParts.push(`id=${ctx.spaceId}`);
    if (ctx.spaceName) spaceParts.push(`name=${JSON.stringify(clipText(ctx.spaceName, 80))}`);
    if (ctx.ownership) spaceParts.push(`ownership=${ctx.ownership}`);
    lines.push(`Active Browseokay Space: ${spaceParts.join(' ') || 'unknown'}`);
    lines.push(
      `Active Tab: ${JSON.stringify(activeTitle)} (${activeUrl})` +
        (activeTargetId ? ` [targetId=${activeTargetId}]` : ''),
    );

    if (selection.mode === 'pinned') {
      const liveMatch =
        (selection.targetId && tabs.find((t) => t.targetId === selection.targetId)) ||
        (selection.url && tabs.find((t) => t.url === selection.url)) ||
        null;
      const pinnedTitle = clipText(liveMatch?.title || selection.title, MAX_TITLE_LEN) || '(untitled)';
      const pinnedUrl = clipText(liveMatch?.url || selection.url, MAX_URL_LEN) || 'about:blank';
      const pinnedTargetId = liveMatch?.targetId || selection.targetId || '';
      const otherSpaceNote =
        !liveMatch && selection.spaceId !== undefined && selection.spaceId !== ctx.spaceId
          ? ` (pinned from spaceId=${selection.spaceId})`
          : '';
      lines.push(
        `Pinned Target Tab (explicitly selected by user): ${JSON.stringify(pinnedTitle)} (${pinnedUrl})` +
          (pinnedTargetId ? ` [targetId=${pinnedTargetId}]` : '') +
          otherSpaceNote,
      );
    }

    lines.push(`Open Tabs in Active Space (${tabs.length}):`);
    const listedTabs = tabs.slice(0, MAX_LISTED_TABS);
    for (let i = 0; i < listedTabs.length; i++) {
      const tab = listedTabs[i];
      const idx = Number.isInteger(tab.index) ? tab.index : i + 1;
      const tabTitle = clipText(tab.title, MAX_TITLE_LEN) || '(untitled)';
      const tabUrl = clipText(tab.url, MAX_URL_LEN) || 'about:blank';
      const activeMarker = tab.active ? ' (active)' : '';
      lines.push(`- [${idx}]${activeMarker} ${JSON.stringify(tabTitle)} — ${tabUrl}`);
    }
    if (tabs.length > listedTabs.length) {
      lines.push(`- ... (${tabs.length - listedTabs.length} more tabs)`);
    }

    const targetSpaceId =
      selection.mode === 'pinned' && selection.spaceId !== undefined && selection.spaceId !== null
        ? selection.spaceId
        : ctx.spaceId;
    const spaceRef = targetSpaceId !== null ? String(targetSpaceId) : '<spaceId>';
    lines.push(
      `Guidance: When the user refers to "this page", "current tab", or "当前网页/页面", refer to the Pinned Target Tab (if present) or Active Tab above. ` +
        `1) For pure reading/summarizing of the currently visible tab, prefer \`browseokay read\` (or \`ego.readActiveTab()\`) silently without opening tabs or taking over control. ` +
        `2) When opening a new website or performing interactive actions, choose autonomously based on the task and user intent between operating in the current Space (Space ${spaceRef} via \`claimTaskSpace(${spaceRef})\`, using \`task.userPage()\` for the current tab or \`await task.newPage()\` for a new tab in the current Space) vs opening an independent \`taskSpace(...)\` (e.g. for background, parallel, or isolated multi-step tasks). Follow explicit user preference if stated, and only ask via \`ask_user_question\` when genuinely ambiguous or potentially disruptive; call \`await task.handOff()\` in the SAME round if login/CAPTCHA appears, or \`await task.finish({ keep: [] })\` when done. ` +
        `\`browseokay\` is already on PATH; do not waste calls on \`which browseokay\`, \`browseokay --help\`, \`browseokay skill\`, or \`ls\` on skill folders.`,
    );
    lines.push('</browser_context>');
    return lines.join('\n');
  }

  #connect() {
    if (this.disposed || this.socket || !this.sockPath) return;

    const sock = net.createConnection(this.sockPath);
    sock.setEncoding('utf8');
    this.socket = sock;
    this.buffer = '';

    sock.on('connect', () => {
      if (this.disposed || this.socket !== sock) return;
      this.reconnectAttempt = 0;
      const rpcId = this.nextRpcId++;
      this.subscribeRpcId = rpcId;
      try {
        sock.write(`${JSON.stringify({ id: rpcId, m: 'subscribeBrowserEvents', p: [{}] })}\n`);
      } catch (err) {
        this.logger?.warn?.(`[browseokay-browser-context] subscribe write failed: ${err?.message || err}`);
      }
    });

    sock.on('data', (chunk) => {
      if (this.disposed || this.socket !== sock) return;
      this.buffer += chunk;
      let nl = this.buffer.indexOf('\n');
      while (nl !== -1) {
        const line = this.buffer.slice(0, nl).trim();
        this.buffer = this.buffer.slice(nl + 1);
        if (line) {
          this.#handleLine(line);
        }
        nl = this.buffer.indexOf('\n');
      }
    });

    const handleDisconnect = (hadError) => {
      if (this.socket === sock) {
        this.socket = null;
        this.subscribeRpcId = null;
      }
      const wasConnected = this.connected;
      this.connected = false;
      this.reason = hadError ? 'error' : 'disconnected';
      if (wasConnected) {
        this.#emit({ type: 'connection', connected: false, reason: this.reason });
      }
      if (!this.disposed) {
        this.#scheduleReconnect();
      }
    };

    sock.on('error', (err) => {
      this.logger?.debug?.(`[browseokay-browser-context] socket error: ${err?.message || err}`);
    });
    sock.on('close', (hadError) => handleDisconnect(hadError));
  }

  #scheduleReconnect() {
    if (this.disposed || this.reconnectTimer || !this.sockPath) return;
    const delay = Math.min(
      this.reconnectMaxMs,
      this.reconnectBaseMs * (2 ** Math.min(this.reconnectAttempt, 6)),
    );
    this.reconnectAttempt += 1;
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = null;
      this.#connect();
    }, delay);
    this.reconnectTimer.unref?.();
  }

  #handleLine(line) {
    let msg;
    try {
      msg = JSON.parse(line);
    } catch {
      return;
    }
    if (!msg || typeof msg !== 'object') return;

    if (msg.id !== undefined && msg.id === this.subscribeRpcId) {
      const rpcResult = msg.r !== undefined ? msg.r : (msg.ok ? msg.result : undefined);
      if (rpcResult && typeof rpcResult === 'object') {
        const snapshot =
          rpcResult.snapshot && typeof rpcResult.snapshot === 'object'
            ? rpcResult.snapshot
            : rpcResult;
        const normalized = normalizeBrowserContext(snapshot);
        this.connected = snapshot.connected !== undefined ? Boolean(snapshot.connected) : true;
        this.context = normalized;
        this.reason = 'initial';
        this.updatedAt = Date.now();
        this.#emit({ type: 'context', reason: this.reason });
      }
      return;
    }

    if (msg.event === 'browser.contextChanged') {
      const normalized = normalizeBrowserContext(msg.data);
      this.connected = true;
      this.context = normalized;
      this.reason = typeof msg.reason === 'string' && msg.reason ? msg.reason : 'updated';
      this.updatedAt = Number.isFinite(msg.ts) ? Number(msg.ts) : Date.now();
      this.#emit({ type: 'context', reason: this.reason });
    }
  }

  #emit(detail) {
    for (const listener of this.listeners) {
      try {
        listener(detail);
      } catch (err) {
        this.logger?.warn?.(`[browseokay-browser-context] listener error: ${err?.message || err}`);
      }
    }
  }

  async openUrlInActiveSpace(rawUrl, options = {}) {
    let parsed;
    try {
      parsed = new URL(String(rawUrl || '').trim());
    } catch {
      throw Object.assign(new Error('invalid URL'), { statusCode: 400 });
    }
    const isHttps = parsed.protocol === 'https:';
    const isLocalDev =
      parsed.protocol === 'http:' &&
      (parsed.hostname === 'localhost' || parsed.hostname === '127.0.0.1');
    if (!isHttps && !isLocalDev) {
      throw Object.assign(new Error('disallowed URL protocol'), { statusCode: 400 });
    }
    if (!this.sockPath) {
      throw Object.assign(new Error('browser agent socket unavailable'), { statusCode: 503 });
    }

    const timeoutMs = Number.isFinite(options.timeoutMs) ? Number(options.timeoutMs) : 5000;
    const initialSpaceId = Number.isFinite(options.spaceId)
      ? Number(options.spaceId)
      : (Number.isFinite(this.context?.spaceId) ? Number(this.context.spaceId) : null);

    return new Promise((resolveOpen, rejectOpen) => {
      const sock = net.createConnection(this.sockPath);
      sock.setEncoding('utf8');
      let buf = '';
      let settled = false;
      let resolvedSpaceId = initialSpaceId;
      let step = 'connect';
      let timer = null;

      const finish = (err, payload) => {
        if (settled) return;
        settled = true;
        if (timer) {
          clearTimeout(timer);
          timer = null;
        }
        const cleanupSocket = () => {
          try {
            sock.destroy();
          } catch {
            // Ignore destroy errors.
          }
        };
        try {
          if (resolvedSpaceId !== null && resolvedSpaceId !== undefined && sock.writable && step !== 'connect') {
            sock.write(
              `${JSON.stringify({ id: 2, m: 'endUserRecording', p: [{ spaceId: resolvedSpaceId }] })}\n`,
              cleanupSocket,
            );
            sock.end();
          } else {
            cleanupSocket();
          }
        } catch {
          cleanupSocket();
        }
        if (err) rejectOpen(err);
        else resolveOpen(payload);
      };

      timer = setTimeout(() => {
        finish(Object.assign(new Error('openUrlInActiveSpace timed out'), { statusCode: 504 }));
      }, timeoutMs);
      timer.unref?.();

      sock.on('error', (err) => {
        finish(Object.assign(new Error(err?.message || 'agent socket error'), { statusCode: 502 }));
      });

      sock.on('close', () => {
        if (!settled) {
          finish(Object.assign(new Error('agent socket closed unexpectedly'), { statusCode: 502 }));
        }
      });

      sock.on('connect', () => {
        step = 'begin';
        const beginOpts = resolvedSpaceId !== null && resolvedSpaceId !== undefined
          ? { spaceId: resolvedSpaceId }
          : {};
        sock.write(`${JSON.stringify({ id: 1, m: 'beginUserRecording', p: [beginOpts] })}\n`);
      });

      sock.on('data', (chunk) => {
        if (settled) return;
        buf += chunk;
        let nl = buf.indexOf('\n');
        while (nl !== -1) {
          const line = buf.slice(0, nl).trim();
          buf = buf.slice(nl + 1);
          nl = buf.indexOf('\n');
          if (!line) continue;

          let msg;
          try {
            msg = JSON.parse(line);
          } catch {
            continue;
          }
          if (!msg || typeof msg !== 'object') continue;

          if (step === 'begin' && msg.id === 1) {
            if (msg.e) {
              finish(Object.assign(new Error(msg.e.message || 'beginUserRecording failed'), { statusCode: 502 }));
              return;
            }
            const resObj = msg.r !== undefined ? msg.r : (msg.ok ? msg.result : null);
            if (resObj && Number.isFinite(resObj.spaceId)) {
              resolvedSpaceId = Number(resObj.spaceId);
            }
            if (resolvedSpaceId === null || resolvedSpaceId === undefined) {
              finish(Object.assign(new Error('no active browser space'), { statusCode: 404 }));
              return;
            }
            step = 'create';
            sock.write(
              `${JSON.stringify({
                space: resolvedSpaceId,
                cdp: JSON.stringify({
                  id: 1,
                  method: 'Target.createTarget',
                  params: { url: parsed.toString() },
                }),
              })}\n`,
            );
            continue;
          }

          if (step === 'create' && Array.isArray(msg.cdpErr)) {
            finish(Object.assign(new Error(String(msg.cdpErr[0] || 'Target.createTarget failed')), { statusCode: 502 }));
            return;
          }

          if (step === 'create' && typeof msg.cdp === 'string') {
            let cdpReply;
            try {
              cdpReply = JSON.parse(msg.cdp);
            } catch {
              continue;
            }
            if (cdpReply?.id === 1) {
              if (cdpReply.error) {
                finish(Object.assign(new Error(cdpReply.error.message || 'Target.createTarget error'), { statusCode: 502 }));
                return;
              }
              finish(null, {
                ok: true,
                spaceId: resolvedSpaceId,
                targetId: String(cdpReply.result?.targetId || ''),
                url: parsed.toString(),
              });
              return;
            }
          }
        }
      });
    });
  }
}
