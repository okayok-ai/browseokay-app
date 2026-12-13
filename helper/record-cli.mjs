import { spawn } from "node:child_process";
import crypto from "node:crypto";
import fs from "node:fs";
import net from "node:net";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const MAX_STEPS = 200;
const MAX_API_CALLS = 60;
const MAX_SCHEMA_CAPTURES = 25;
const RECORDABLE_URL_RE = /^(https?:|file:|data:)/i;
const ANALYTICS_HOST_RE =
  /(?:google-analytics|googletagmanager|doubleclick|sentry|datadoghq|clarity\.ms|hotjar|mixpanel|amplitude|segment\.io|cnzz|umeng|growingio)\./i;
const SIGNED_HEADER_RE =
  /^(?:x-s|x-t|x-s-common|x-sign|x-signature|x-gorgon|x-khronos|x-ladon|x-argus|x-bogus|x-antispider|x-csrf-token|x-xsrf-token|zp-stoken|__zp_stoken__|x-zp-.*)$|signature|stoken|bogus|gorgon|captcha/i;
const SIGNED_QUERY_RE =
  /^(?:sign|signature|_signature|x-s|x-t|stoken|__zp_stoken__|a_bogus|mstoken|x-bogus|w_rid|wts|captcha|nonce)$/i;
const SENSITIVE_QUERY_RE =
  /token|key|secret|auth|passw|pwd|sign|stoken|phone|mobile|email|otp|code/i;
const SENSITIVE_AUTOCOMPLETE_RE =
  /password|current-password|new-password|one-time-code|cc-/i;
const SENSITIVE_ATTR_RE =
  /passw|pwd|secret|token|cvv|cvc|otp|pin|verification.?code/i;

export function detectSignedApiRequest({ url = "", method = "GET", headers = {}, status = 0 } = {}) {
  const reasons = [];
  if (headers && typeof headers === "object") {
    for (const rawName of Object.keys(headers)) {
      const name = String(rawName || "").toLowerCase();
      if (SIGNED_HEADER_RE.test(name)) {
        reasons.push(`header:${name}`);
      }
    }
  }
  try {
    const parsed = new URL(String(url));
    for (const key of parsed.searchParams.keys()) {
      if (SIGNED_QUERY_RE.test(String(key || ""))) {
        reasons.push(`query:${key}`);
      }
    }
  } catch {}
  if (status === 403 || status === 429 || status === 451) {
    reasons.push(`status:${status}`);
  }
  const unique = [...new Set(reasons)];
  return {
    signed: unique.length > 0,
    reasons: unique,
    method: String(method || "GET").toUpperCase(),
  };
}

export function sanitizeApiUrl(rawUrl) {
  try {
    const parsed = new URL(String(rawUrl));
    const queryKeys = [];
    const safePairs = [];
    for (const [key, val] of parsed.searchParams.entries()) {
      queryKeys.push(key);
      if (SENSITIVE_QUERY_RE.test(key)) {
        safePairs.push(`${key}=[REDACTED]`);
      } else {
        const cleanVal = String(val || "").slice(0, 32);
        safePairs.push(`${key}=${cleanVal}`);
      }
    }
    const qs = safePairs.length > 0 ? `?${safePairs.join("&")}` : "";
    return {
      origin: parsed.origin,
      pathname: parsed.pathname || "/",
      queryKeys: [...new Set(queryKeys)].sort(),
      urlTemplate: `${parsed.origin}${parsed.pathname || "/"}${qs}`,
    };
  } catch {
    return {
      origin: "",
      pathname: "/",
      queryKeys: [],
      urlTemplate: clipText(String(rawUrl || ""), 200),
    };
  }
}

export function summarizeJsonSchema(value, depth = 0) {
  if (value === null) return "null";
  if (Array.isArray(value)) {
    if (value.length === 0) return [];
    if (depth >= 3) return ["..."];
    return [summarizeJsonSchema(value[0], depth + 1)];
  }
  const t = typeof value;
  if (t !== "object") return t;
  if (depth >= 3) return "{...}";
  const out = {};
  let count = 0;
  for (const [k, v] of Object.entries(value)) {
    if (count >= 16) {
      out["..."] = `${Object.keys(value).length - 16} more keys`;
      break;
    }
    out[k] = summarizeJsonSchema(v, depth + 1);
    count += 1;
  }
  return out;
}

export function classifyReplayHint({ method = "GET", signed = false, status = 0 } = {}) {
  const m = String(method || "GET").toUpperCase();
  if (signed) return "ui_only";
  if (m === "GET" && status >= 200 && status < 300) return "safe_read_api";
  return "ui_or_confirmed_write";
}

function isSameSiteUrl(reqUrl, tabUrl) {
  try {
    const r = new URL(reqUrl);
    if (r.protocol !== "http:" && r.protocol !== "https:") return false;
    if (ANALYTICS_HOST_RE.test(r.hostname)) return false;
    if (!tabUrl || !/^https?:/i.test(tabUrl)) return true;
    const t = new URL(tabUrl);
    if (r.hostname === t.hostname) return true;
    if (r.hostname === "127.0.0.1" || r.hostname === "localhost" || t.hostname === "127.0.0.1" || t.hostname === "localhost") {
      return r.hostname === t.hostname;
    }
    const tail2 = (h) => h.split(".").slice(-2).join(".");
    return tail2(r.hostname) === tail2(t.hostname);
  } catch {
    return false;
  }
}

export const RECORDER_SENSOR_SCRIPT = `(() => {
  if (window.__browseokayRecorderInstalled) return;
  window.__browseokayRecorderInstalled = true;

  var SENSITIVE_AUTO = /password|current-password|new-password|one-time-code|cc-/i;
  var SENSITIVE_NAME = /passw|pwd|secret|token|cvv|cvc|otp|pin/i;
  var INTERACTIVE_SEL = [
    'a', 'button', 'input', 'select', 'textarea', 'summary', 'label',
    '[role="button"]', '[role="link"]', '[role="tab"]', '[role="menuitem"]',
    '[role="option"]', '[role="checkbox"]', '[role="radio"]',
    '[role="switch"]', '[role="combobox"]', '[contenteditable="true"]', '[contenteditable=""]'
  ].join(',');

  var pendingInputs = new Map();

  function emit(payload) {
    try {
      if (typeof window.__browseokayRecordEvent === 'function') {
        window.__browseokayRecordEvent(JSON.stringify(payload));
      }
    } catch (_e) {}
  }

  function clip(val, max) {
    if (typeof val !== 'string') return '';
    var s = val.replace(/\\s+/g, ' ').trim();
    return s.length > max ? s.slice(0, max - 1) + '…' : s;
  }

  function cssEscape(str) {
    if (typeof CSS !== 'undefined' && typeof CSS.escape === 'function') {
      return CSS.escape(str);
    }
    return String(str).replace(/([^a-zA-Z0-9_-])/g, '\\\\$1');
  }

  function isLikelyRandomId(id) {
    return /^[:rR][0-9a-zA-Z]+:?$/.test(id) || /--\\d{4,}|[a-f0-9]{12,}/i.test(id);
  }

  function buildSelectors(el) {
    var out = [];
    var tag = (el.tagName || '').toLowerCase();
    var testId = el.getAttribute('data-testid') || el.getAttribute('data-test');
    if (testId) {
      var attr = el.hasAttribute('data-testid') ? 'data-testid' : 'data-test';
      out.push('[' + attr + '="' + testId.replace(/"/g, '\\\\"') + '"]');
    }
    if (el.id && !isLikelyRandomId(el.id)) {
      out.push('#' + cssEscape(el.id));
    }
    var name = el.getAttribute('name');
    if (name && tag) {
      out.push(tag + '[name="' + name.replace(/"/g, '\\\\"') + '"]');
    }
    var aria = el.getAttribute('aria-label');
    if (aria && tag) {
      out.push(tag + '[aria-label="' + aria.replace(/"/g, '\\\\"') + '"]');
    }
    var role = el.getAttribute('role') || (tag === 'button' ? 'button' : tag === 'a' && el.hasAttribute('href') ? 'link' : '');
    var labelText = clip(aria || el.innerText || el.textContent || el.value || '', 48);
    if (role && labelText) {
      out.push('loc=role:' + role + '[name=' + JSON.stringify(labelText) + ']');
    }
    if (tag === 'input' && el.type) {
      var ph = el.getAttribute('placeholder');
      if (ph) out.push('input[placeholder="' + ph.replace(/"/g, '\\\\"') + '"]');
    }
    if (out.length === 0 && tag) {
      var path = tag;
      if (el.classList && el.classList.length > 0 && el.classList.length <= 3) {
        var cls = Array.from(el.classList).filter(function (c) { return c.length < 32 && !/^css-/.test(c); });
        if (cls.length > 0) path += '.' + cls.map(cssEscape).join('.');
      }
      out.push(path);
    }
    return out.slice(0, 5);
  }

  function isSensitive(el) {
    if (!el || !el.getAttribute) return false;
    var tag = (el.tagName || '').toLowerCase();
    var inputType = tag === 'input' ? (el.type || 'text').toLowerCase() : '';
    if (inputType === 'password') return true;
    var ac = el.getAttribute('autocomplete') || '';
    if (SENSITIVE_AUTO.test(ac)) return true;
    var combined = [el.getAttribute('name') || '', el.id || '', el.getAttribute('aria-label') || ''].join(' ');
    return SENSITIVE_NAME.test(combined);
  }

  function describeTarget(el) {
    var tag = (el.tagName || '').toLowerCase();
    var inputType = tag === 'input' ? (el.type || 'text').toLowerCase() : '';
    var textSource = (tag === 'input' || tag === 'textarea' || tag === 'select')
      ? (el.getAttribute('aria-label') || el.getAttribute('placeholder') || '')
      : (el.innerText || el.textContent || '');
    return {
      tag: tag,
      inputType: inputType,
      role: el.getAttribute('role') || '',
      ariaLabel: clip(el.getAttribute('aria-label') || '', 80),
      placeholder: clip(el.getAttribute('placeholder') || '', 80),
      name: clip(el.getAttribute('name') || '', 80),
      text: clip(textSource, 80),
      href: tag === 'a' ? (el.getAttribute('href') || '') : '',
      selectors: buildSelectors(el),
      sensitive: isSensitive(el),
    };
  }

  function flushInput(el) {
    var entry = pendingInputs.get(el);
    if (!entry) return;
    clearTimeout(entry.timer);
    pendingInputs.delete(el);
    entry.send();
  }

  function flushAllInputs() {
    Array.from(pendingInputs.keys()).forEach(flushInput);
  }

  window.__browseokayFlushRecorder = flushAllInputs;

  function findClickable(node) {
    if (!node || node.nodeType !== 1) return null;
    if (typeof node.closest === 'function') {
      var match = node.closest(INTERACTIVE_SEL);
      if (match) return match;
    }
    return node;
  }

  function isTextEditable(el) {
    if (!el || el.nodeType !== 1) return false;
    var tag = (el.tagName || '').toLowerCase();
    if (tag === 'textarea') return true;
    if (tag === 'input') {
      var t = (el.type || 'text').toLowerCase();
      return t !== 'checkbox' && t !== 'radio' && t !== 'file' && t !== 'submit' && t !== 'button' && t !== 'reset' && t !== 'range' && t !== 'color';
    }
    return el.isContentEditable === true;
  }

  function sendFill(el) {
    var info = describeTarget(el);
    var tag = info.tag;
    var raw = (tag === 'input' || tag === 'textarea') ? (el.value || '') : (el.textContent || '');
    var val = info.sensitive ? '[REDACTED]' : clip(raw, 500);
    emit({
      type: 'fill',
      ts: Date.now(),
      url: location.href,
      title: document.title,
      value: val,
      target: info,
    });
  }

  document.addEventListener('click', function (ev) {
    var target = findClickable(ev.target);
    if (!target) return;
    Array.from(pendingInputs.keys()).forEach(function (el) {
      if (el !== target) flushInput(el);
    });
    var info = describeTarget(target);
    if (info.tag === 'select' || (info.tag === 'input' && info.inputType === 'file')) {
      return;
    }
    emit({
      type: 'click',
      ts: Date.now(),
      url: location.href,
      title: document.title,
      target: info,
    });
  }, true);

  document.addEventListener('input', function (ev) {
    var el = ev.target;
    if (!isTextEditable(el)) return;
    var existing = pendingInputs.get(el);
    if (existing) clearTimeout(existing.timer);
    var entry = {
      send: function () { sendFill(el); },
      timer: setTimeout(function () {
        pendingInputs.delete(el);
        sendFill(el);
      }, 250),
    };
    pendingInputs.set(el, entry);
  }, true);

  document.addEventListener('change', function (ev) {
    var el = ev.target;
    if (!el || el.nodeType !== 1) return;
    var tag = (el.tagName || '').toLowerCase();
    if (tag === 'select') {
      var opt = el.selectedOptions && el.selectedOptions[0];
      emit({
        type: 'select',
        ts: Date.now(),
        url: location.href,
        title: document.title,
        value: clip(el.value || '', 200),
        label: clip(opt ? (opt.textContent || '') : '', 120),
        target: describeTarget(el),
      });
      return;
    }
    if (tag === 'input') {
      var t = (el.type || 'text').toLowerCase();
      if (t === 'checkbox' || t === 'radio') {
        emit({
          type: 'check',
          ts: Date.now(),
          url: location.href,
          title: document.title,
          checked: Boolean(el.checked),
          target: describeTarget(el),
        });
        return;
      }
      if (t === 'file') {
        var names = el.files ? Array.from(el.files).map(function (f) { return f.name; }) : [];
        emit({
          type: 'upload',
          ts: Date.now(),
          url: location.href,
          title: document.title,
          files: names.slice(0, 20),
          target: describeTarget(el),
        });
        return;
      }
    }
    if (isTextEditable(el)) {
      if (pendingInputs.has(el)) flushInput(el);
      else sendFill(el);
    }
  }, true);

  document.addEventListener('blur', function (ev) {
    var el = ev.target;
    if (el && pendingInputs.has(el)) flushInput(el);
  }, true);

  document.addEventListener('submit', function (ev) {
    flushAllInputs();
    var form = ev.target;
    if (!form || form.nodeType !== 1) return;
    emit({
      type: 'submit',
      ts: Date.now(),
      url: location.href,
      title: document.title,
      target: describeTarget(form),
    });
  }, true);

  document.addEventListener('keydown', function (ev) {
    if (ev.key !== 'Enter' || ev.shiftKey || ev.metaKey || ev.ctrlKey || ev.altKey) return;
    var el = ev.target;
    if (!el || el.nodeType !== 1) return;
    var tag = (el.tagName || '').toLowerCase();
    if (tag === 'input' || isTextEditable(el)) {
      flushInput(el);
      emit({
        type: 'press',
        ts: Date.now(),
        url: location.href,
        title: document.title,
        key: 'Enter',
        target: describeTarget(el),
      });
    }
  }, true);
})();`;

function clipText(val, maxLen) {
  const s = typeof val === "string" ? val.replace(/\s+/g, " ").trim() : "";
  if (!s) return "";
  return s.length > maxLen ? `${s.slice(0, maxLen - 1)}…` : s;
}

function isSensitiveTarget(target) {
  if (!target || typeof target !== "object") return false;
  if (target.sensitive) return true;
  if (String(target.inputType || "").toLowerCase() === "password") return true;
  const combined = `${target.name || ""} ${target.ariaLabel || ""} ${target.placeholder || ""}`;
  return SENSITIVE_ATTR_RE.test(combined) || SENSITIVE_AUTOCOMPLETE_RE.test(combined);
}

function targetFingerprint(target) {
  if (!target || typeof target !== "object") return "";
  const firstSel = Array.isArray(target.selectors) ? target.selectors[0] || "" : "";
  return `${firstSel}|${target.tag || ""}|${target.name || ""}|${target.ariaLabel || ""}`;
}

function sanitizeStep(raw, extra = {}) {
  const target = raw.target && typeof raw.target === "object"
    ? {
        tag: clipText(raw.target.tag, 24),
        ...(raw.target.inputType ? { inputType: clipText(raw.target.inputType, 24) } : {}),
        ...(raw.target.role ? { role: clipText(raw.target.role, 32) } : {}),
        ...(raw.target.ariaLabel ? { ariaLabel: clipText(raw.target.ariaLabel, 80) } : {}),
        ...(raw.target.placeholder ? { placeholder: clipText(raw.target.placeholder, 80) } : {}),
        ...(raw.target.name ? { name: clipText(raw.target.name, 80) } : {}),
        ...(raw.target.text ? { text: clipText(raw.target.text, 80) } : {}),
        ...(raw.target.href ? { href: clipText(raw.target.href, 200) } : {}),
        selectors: Array.isArray(raw.target.selectors)
          ? raw.target.selectors.map((s) => clipText(String(s), 160)).filter(Boolean).slice(0, 5)
          : [],
      }
    : undefined;

  const sensitive = isSensitiveTarget(raw.target);
  const step = {
    type: String(raw.type || "unknown"),
    ts: Number.isFinite(raw.ts) ? Number(raw.ts) : Date.now(),
    ...(extra.targetId ? { targetId: extra.targetId } : {}),
    ...(raw.url ? { url: clipText(raw.url, 240) } : {}),
    ...(raw.title ? { title: clipText(raw.title, 120) } : {}),
    ...(target ? { target } : {}),
  };

  if (raw.type === "fill") {
    step.value = sensitive ? "[REDACTED]" : clipText(raw.value ?? "", 500);
    if (sensitive) step.sensitive = true;
  } else if (raw.type === "select") {
    step.value = clipText(raw.value ?? "", 200);
    if (raw.label) step.label = clipText(raw.label, 120);
  } else if (raw.type === "check") {
    step.checked = Boolean(raw.checked);
  } else if (raw.type === "upload") {
    step.files = Array.isArray(raw.files) ? raw.files.slice(0, 20) : [];
  } else if (raw.type === "press") {
    step.key = clipText(raw.key || "Enter", 32);
  } else if (raw.type === "tab_switch" || raw.type === "navigate") {
    if (raw.fromUrl) step.fromUrl = clipText(raw.fromUrl, 240);
  }

  return step;
}

export function formatStepSummary(step) {
  const label =
    step.target?.ariaLabel ||
    step.target?.text ||
    step.target?.placeholder ||
    step.target?.name ||
    step.target?.selectors?.[0] ||
    step.target?.tag ||
    step.title ||
    step.url ||
    "element";
  switch (step.type) {
    case "click":
      return `click ${label}`;
    case "fill":
      return `fill ${label} = ${step.sensitive ? "[REDACTED]" : JSON.stringify(step.value || "")}`;
    case "select":
      return `select ${label} -> ${JSON.stringify(step.label || step.value || "")}`;
    case "check":
      return `${step.checked ? "check" : "uncheck"} ${label}`;
    case "upload":
      return `upload ${(step.files || []).join(", ")}`;
    case "submit":
      return `submit ${label}`;
    case "press":
      return `press ${step.key || "Enter"}`;
    case "tab_switch":
      return `switch tab -> ${step.title || step.url || ""}`;
    case "navigate":
      return `navigate -> ${step.url || ""}`;
    default:
      return step.type;
  }
}

export class UserRecordingSession {
  constructor(options = {}) {
    this.sockPath = typeof options.sockPath === "string" ? options.sockPath.trim() : "";
    this.traceFile = typeof options.traceFile === "string" ? options.traceFile : "";
    this.onUpdate = typeof options.onUpdate === "function" ? options.onUpdate : null;

    this.active = false;
    this.spaceId = null;
    this.startedAt = 0;
    this.startUrl = "";
    this.steps = [];
    this.apiCalls = [];

    this.socket = null;
    this.buffer = "";
    this.nextRpcId = 1;
    this.nextCdpId = 1;
    this.pendingRpc = new Map();
    this.pendingCdp = new Map();
    this.attachedTargets = new Map(); // targetId -> cdpSessionId
    this.sessionToTarget = new Map(); // cdpSessionId -> targetId
    this.targetUrls = new Map(); // targetId -> latest URL
    this.pendingNetwork = new Map(); // `${cdpSessionId}:${requestId}` -> req meta
    this.apiCallIndex = new Map(); // dedupeKey -> apiCall entry
    this.schemaFetches = new Set();
    this.attachingTargets = new Set();
    this.lastActiveTargetId = "";
    this.lastActiveUrl = "";
  }

  status() {
    const lastStep = this.steps.length > 0 ? this.steps[this.steps.length - 1] : null;
    return {
      ok: true,
      active: this.active,
      spaceId: this.spaceId,
      startedAt: this.startedAt,
      stepCount: this.steps.length,
      apiCount: this.apiCalls.length,
      ...(lastStep ? { lastStep: formatStepSummary(lastStep) } : {}),
      ...(this.traceFile ? { traceFile: this.traceFile } : {}),
    };
  }

  async start({ spaceId } = {}) {
    if (this.active) {
      return { ok: true, recording: true, ...this.status() };
    }
    if (!this.sockPath) {
      throw new Error("Missing BROWSEOKAY_AGENT_SOCK path");
    }

    await this.#connect();

    const beginOpts = Number.isInteger(spaceId) && spaceId > 0 ? { spaceId } : {};
    const beginRes = await this.#callRpc("beginUserRecording", [beginOpts]);
    const resolvedSpaceId = beginRes?.spaceId ?? spaceId;
    if (!Number.isInteger(resolvedSpaceId) || resolvedSpaceId <= 0) {
      this.#cleanupSocket();
      throw new Error("beginUserRecording did not return a valid spaceId");
    }

    this.active = true;
    this.spaceId = resolvedSpaceId;
    this.startedAt = Date.now();
    this.steps = [];
    this.apiCalls = [];
    this.apiCallIndex.clear();
    this.pendingNetwork.clear();
    this.targetUrls.clear();
    this.schemaFetches.clear();

    try {
      const subRes = await this.#callRpc("subscribeBrowserEvents", [{}]);
      const snapshot = subRes?.snapshot && typeof subRes.snapshot === "object"
        ? subRes.snapshot
        : subRes;
      this.startUrl = clipText(snapshot?.url || "", 240);
      if (snapshot && Array.isArray(snapshot.tabs)) {
        const activeTab = snapshot.tabs.find((t) => t.active) || snapshot.tabs[0];
        this.lastActiveTargetId = activeTab?.targetId || "";
        this.lastActiveUrl = activeTab?.url || snapshot.url || "";
      }
    } catch {
      // Event subscription is additive; continue with initial Target.getTargets.
    }

    await this.#syncTargets();
    this.#notifyUpdate();

    return {
      ok: true,
      recording: true,
      active: true,
      spaceId: this.spaceId,
      startedAt: this.startedAt,
      stepCount: this.steps.length,
      ...(this.traceFile ? { traceFile: this.traceFile } : {}),
    };
  }

  async stop() {
    if (!this.active) {
      return {
        ok: true,
        recording: false,
        active: false,
        spaceId: this.spaceId,
        stepCount: this.steps.length,
        steps: this.steps,
      };
    }

    // Best-effort in-page flush so keystrokes just before stop are never lost.
    for (const cdpSessionId of this.attachedTargets.values()) {
      try {
        await Promise.race([
          this.#callCdp(
            "Runtime.evaluate",
            { expression: "window.__browseokayFlushRecorder && window.__browseokayFlushRecorder()" },
            cdpSessionId,
          ),
          new Promise((r) => setTimeout(r, 200)),
        ]);
      } catch {
        // Ignore target teardown races.
      }
    }
    if (this.schemaFetches.size > 0) {
      await Promise.race([
        Promise.allSettled([...this.schemaFetches]),
        new Promise((r) => setTimeout(r, 300)),
      ]);
    }
    await new Promise((r) => setTimeout(r, 30));

    const endedAt = Date.now();
    const trace = {
      ok: true,
      recording: false,
      active: false,
      spaceId: this.spaceId,
      startedAt: this.startedAt,
      endedAt,
      durationMs: Math.max(0, endedAt - this.startedAt),
      startUrl: this.startUrl,
      stepCount: this.steps.length,
      apiCount: this.apiCalls.length,
      ...(this.traceFile ? { traceFile: this.traceFile } : {}),
      steps: this.steps.slice(),
      apiCalls: this.apiCalls.slice(),
    };

    const recordedSpaceId = this.spaceId;
    this.active = false;

    for (const [targetId, cdpSessionId] of this.attachedTargets.entries()) {
      try {
        await Promise.race([
          this.#callCdp("Target.detachFromTarget", { sessionId: cdpSessionId, targetId }),
          new Promise((r) => setTimeout(r, 150)),
        ]);
      } catch {
        // Ignore detach errors.
      }
    }

    try {
      if (this.socket && this.socket.writable && recordedSpaceId) {
        await Promise.race([
          this.#callRpc("endUserRecording", [{ spaceId: recordedSpaceId }]),
          new Promise((r) => setTimeout(r, 500)),
        ]);
      }
    } catch {
      // Closing socket also triggers C++ UnbindFromSpaceOnUI -> SetUserRecording(false).
    }

    this.#cleanupSocket();
    this.#notifyUpdate();
    return trace;
  }

  #connect() {
    return new Promise((resolve, reject) => {
      const sock = net.createConnection(this.sockPath);
      sock.setEncoding("utf8");
      this.socket = sock;
      this.buffer = "";

      const onInitialError = (err) => {
        sock.removeListener("connect", onConnect);
        this.#cleanupSocket();
        reject(err);
      };
      const onConnect = () => {
        sock.removeListener("error", onInitialError);
        sock.on("error", () => {});
        resolve();
      };

      sock.once("error", onInitialError);
      sock.once("connect", onConnect);
      sock.on("data", (chunk) => this.#onData(chunk));
      sock.on("close", () => this.#onSocketClosed());
    });
  }

  #cleanupSocket() {
    const err = new Error("AgentChannel recording socket closed");
    for (const { reject } of this.pendingRpc.values()) reject(err);
    for (const { reject } of this.pendingCdp.values()) reject(err);
    this.pendingRpc.clear();
    this.pendingCdp.clear();
    this.attachedTargets.clear();
    this.sessionToTarget.clear();
    this.targetUrls.clear();
    this.pendingNetwork.clear();
    this.attachingTargets.clear();
    if (this.socket) {
      try {
        this.socket.destroy();
      } catch {}
      this.socket = null;
    }
  }

  #onSocketClosed() {
    const err = new Error("AgentChannel recording socket closed");
    for (const { reject } of this.pendingRpc.values()) reject(err);
    for (const { reject } of this.pendingCdp.values()) reject(err);
    this.pendingRpc.clear();
    this.pendingCdp.clear();
    this.socket = null;
  }

  #callRpc(method, params = []) {
    if (!this.socket || !this.socket.writable) {
      return Promise.reject(new Error("AgentChannel socket not connected"));
    }
    const id = this.nextRpcId++;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pendingRpc.delete(id);
        reject(new Error(`RPC timeout: ${method}`));
      }, 10_000);
      timer.unref?.();
      this.pendingRpc.set(id, {
        resolve: (val) => {
          clearTimeout(timer);
          resolve(val);
        },
        reject: (err) => {
          clearTimeout(timer);
          reject(err);
        },
      });
      this.socket.write(`${JSON.stringify({ id, m: method, p: params })}\n`);
    });
  }

  #callCdp(method, params = {}, cdpSessionId = undefined) {
    if (!this.socket || !this.socket.writable) {
      return Promise.reject(new Error("AgentChannel socket not connected"));
    }
    const id = this.nextCdpId++;
    const payload = { id, method, params, ...(cdpSessionId ? { sessionId: cdpSessionId } : {}) };
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pendingCdp.delete(id);
        reject(new Error(`CDP timeout: ${method}`));
      }, 10_000);
      timer.unref?.();
      this.pendingCdp.set(id, {
        resolve: (val) => {
          clearTimeout(timer);
          resolve(val);
        },
        reject: (err) => {
          clearTimeout(timer);
          reject(err);
        },
      });
      this.socket.write(
        `${JSON.stringify({ space: this.spaceId, cdp: JSON.stringify(payload) })}\n`,
      );
    });
  }

  #onData(chunk) {
    this.buffer += chunk;
    let nl = this.buffer.indexOf("\n");
    while (nl !== -1) {
      const line = this.buffer.slice(0, nl).trim();
      this.buffer = this.buffer.slice(nl + 1);
      if (line) this.#handleLine(line);
      nl = this.buffer.indexOf("\n");
    }
  }

  #handleLine(line) {
    let msg;
    try {
      msg = JSON.parse(line);
    } catch {
      return;
    }
    if (!msg || typeof msg !== "object") return;

    if (msg.id !== undefined && this.pendingRpc.has(msg.id)) {
      const entry = this.pendingRpc.get(msg.id);
      this.pendingRpc.delete(msg.id);
      if (msg.e) {
        entry.reject(new Error(msg.e.message || "RPC error"));
      } else if (msg.ok === false) {
        entry.reject(new Error(msg.error?.message || "RPC error"));
      } else {
        entry.resolve(msg.r !== undefined ? msg.r : msg.result);
      }
      return;
    }

    if (typeof msg.cdp === "string") {
      let cdp;
      try {
        cdp = JSON.parse(msg.cdp);
      } catch {
        return;
      }
      if (!cdp || typeof cdp !== "object") return;
      if (cdp.id !== undefined && this.pendingCdp.has(cdp.id)) {
        const entry = this.pendingCdp.get(cdp.id);
        this.pendingCdp.delete(cdp.id);
        if (cdp.error) entry.reject(new Error(cdp.error.message || "CDP error"));
        else entry.resolve(cdp.result || {});
        return;
      }
      if (
        cdp.method === "Runtime.bindingCalled" &&
        cdp.params?.name === "__browseokayRecordEvent" &&
        typeof cdp.params?.payload === "string"
      ) {
        const targetId = this.sessionToTarget.get(cdp.sessionId || "") || "";
        this.#handleDomEvent(cdp.params.payload, targetId);
      } else if (cdp.method === "Network.requestWillBeSent") {
        this.#handleNetworkRequest(cdp.sessionId || "", cdp.params);
      } else if (cdp.method === "Network.responseReceived") {
        this.#handleNetworkResponse(cdp.sessionId || "", cdp.params);
      } else if (cdp.method === "Network.loadingFinished") {
        this.#handleNetworkFinished(cdp.sessionId || "", cdp.params);
      }
      return;
    }

    if (msg.event === "browser.contextChanged" && msg.data) {
      this.#handleContextChanged(msg.data);
    }
  }

  #handleContextChanged(data) {
    if (!this.active) return;
    if (Number.isFinite(data.spaceId) && Number(data.spaceId) !== this.spaceId) {
      return;
    }
    const tabs = Array.isArray(data.tabs) ? data.tabs : [];
    for (const tab of tabs) {
      if (tab?.targetId && tab?.url) {
        this.targetUrls.set(tab.targetId, tab.url);
      }
      if (
        tab?.targetId &&
        RECORDABLE_URL_RE.test(tab.url || "") &&
        !this.attachedTargets.has(tab.targetId) &&
        !this.attachingTargets.has(tab.targetId)
      ) {
        void this.#attachTarget(tab.targetId);
      }
    }
    const activeTab = tabs.find((t) => t.active) || null;
    if (!activeTab) return;

    const nextTargetId = activeTab.targetId || "";
    const nextUrl = activeTab.url || data.url || "";
    const nextTitle = activeTab.title || data.title || "";

    if (nextTargetId && this.lastActiveTargetId && nextTargetId !== this.lastActiveTargetId) {
      this.#appendStep(
        sanitizeStep(
          { type: "tab_switch", ts: Date.now(), url: nextUrl, title: nextTitle },
          { targetId: nextTargetId },
        ),
      );
      this.lastActiveTargetId = nextTargetId;
      this.lastActiveUrl = nextUrl;
      return;
    }

    if (nextUrl && this.lastActiveUrl && nextUrl !== this.lastActiveUrl) {
      const last = this.steps[this.steps.length - 1];
      if (!(last?.type === "navigate" && last?.url === nextUrl && Date.now() - last.ts < 500)) {
        this.#appendStep(
          sanitizeStep(
            {
              type: "navigate",
              ts: Date.now(),
              url: nextUrl,
              fromUrl: this.lastActiveUrl,
              title: nextTitle,
            },
            { targetId: nextTargetId || this.lastActiveTargetId },
          ),
        );
      }
    }
    if (nextTargetId) this.lastActiveTargetId = nextTargetId;
    if (nextUrl) this.lastActiveUrl = nextUrl;
  }

  #handleDomEvent(payloadStr, targetId) {
    if (!this.active) return;
    let raw;
    try {
      raw = JSON.parse(payloadStr);
    } catch {
      return;
    }
    if (!raw || typeof raw !== "object" || !raw.type) return;
    this.#appendStep(sanitizeStep(raw, { targetId }));
  }

  #appendStep(step) {
    if (!this.active) return;
    const prev = this.steps[this.steps.length - 1];
    if (prev && step.type === "fill" && prev.type === "fill") {
      if (
        prev.targetId === step.targetId &&
        targetFingerprint(prev.target) === targetFingerprint(step.target)
      ) {
        this.steps[this.steps.length - 1] = step;
        this.#notifyUpdate();
        return;
      }
    }
    if (prev && step.type === "click" && prev.type === "click") {
      if (
        prev.targetId === step.targetId &&
        targetFingerprint(prev.target) === targetFingerprint(step.target) &&
        Math.abs(step.ts - prev.ts) < 150
      ) {
        return;
      }
    }
    if (this.steps.length >= MAX_STEPS) return;
    this.steps.push(step);
    this.#notifyUpdate();
  }

  #handleNetworkRequest(cdpSessionId, params) {
    if (!this.active || !params?.requestId || !params?.request?.url) return;
    const type = String(params.type || "");
    if (type !== "XHR" && type !== "Fetch") return;
    const targetId = this.sessionToTarget.get(cdpSessionId) || "";
    const tabUrl = this.targetUrls.get(targetId) || params.documentURL || this.lastActiveUrl || "";
    if (!isSameSiteUrl(params.request.url, tabUrl)) return;
    if (this.pendingNetwork.size > 300) this.pendingNetwork.clear();

    const sig = detectSignedApiRequest({
      url: params.request.url,
      method: params.request.method,
      headers: params.request.headers || {},
    });
    const sanitized = sanitizeApiUrl(params.request.url);
    this.pendingNetwork.set(`${cdpSessionId}:${params.requestId}`, {
      requestId: params.requestId,
      cdpSessionId,
      method: sig.method,
      ...sanitized,
      rawUrl: params.request.url,
      signed: sig.signed,
      signReasons: sig.reasons,
      ts: Date.now(),
      captureEntryKey: "",
    });
  }

  #handleNetworkResponse(cdpSessionId, params) {
    if (!this.active || !params?.requestId || !params?.response) return;
    const netKey = `${cdpSessionId}:${params.requestId}`;
    const reqMeta = this.pendingNetwork.get(netKey);
    if (!reqMeta) return;

    const mime = String(params.response.mimeType || "").toLowerCase();
    const resHeaders = params.response.headers || {};
    const ct = String(resHeaders["content-type"] || resHeaders["Content-Type"] || "").toLowerCase();
    if (!mime.includes("json") && !ct.includes("json")) {
      this.pendingNetwork.delete(netKey);
      return;
    }

    const status = Number(params.response.status) || 0;
    const postSig = detectSignedApiRequest({
      url: reqMeta.rawUrl,
      method: reqMeta.method,
      headers: {},
      status,
    });
    const signed = reqMeta.signed || postSig.signed;
    const signReasons = [...new Set([...reqMeta.signReasons, ...postSig.reasons])];
    const replayHint = classifyReplayHint({ method: reqMeta.method, signed, status });
    const dedupeKey = `${reqMeta.method} ${reqMeta.origin}${reqMeta.pathname}?${reqMeta.queryKeys.join(",")}`;

    let entry = this.apiCallIndex.get(dedupeKey);
    if (entry) {
      entry.count += 1;
      entry.status = status;
      if (signed) {
        entry.signed = true;
        entry.signReasons = [...new Set([...entry.signReasons, ...signReasons])];
        entry.replayHint = "ui_only";
      }
      reqMeta.captureEntryKey = dedupeKey;
      return;
    }

    if (this.apiCalls.length >= MAX_API_CALLS) {
      this.pendingNetwork.delete(netKey);
      return;
    }

    entry = {
      method: reqMeta.method,
      origin: reqMeta.origin,
      pathname: reqMeta.pathname,
      urlTemplate: reqMeta.urlTemplate,
      queryKeys: reqMeta.queryKeys,
      status,
      signed,
      ...(signReasons.length > 0 ? { signReasons } : {}),
      replayHint,
      count: 1,
    };
    this.apiCallIndex.set(dedupeKey, entry);
    this.apiCalls.push(entry);
    reqMeta.captureEntryKey = dedupeKey;
  }

  #handleNetworkFinished(cdpSessionId, params) {
    if (!params?.requestId) return;
    const netKey = `${cdpSessionId}:${params.requestId}`;
    const reqMeta = this.pendingNetwork.get(netKey);
    this.pendingNetwork.delete(netKey);
    if (!this.active || !reqMeta || !reqMeta.captureEntryKey) return;

    const entry = this.apiCallIndex.get(reqMeta.captureEntryKey);
    if (!entry || entry.responseSchema || this.apiCalls.length > MAX_SCHEMA_CAPTURES) return;

    const task = (async () => {
      try {
        const bodyRes = await Promise.race([
          this.#callCdp("Network.getResponseBody", { requestId: params.requestId }, cdpSessionId),
          new Promise((_, rej) => setTimeout(() => rej(new Error("timeout")), 250)),
        ]);
        if (!bodyRes?.body || bodyRes.base64Encoded) return;
        if (bodyRes.body.length > 262144) return;
        const parsed = JSON.parse(bodyRes.body);
        entry.responseSchema = summarizeJsonSchema(parsed);
      } catch {
        // Ignore body fetch timeouts/redirects cleanly.
      }
    })();
    this.schemaFetches.add(task);
    task.finally(() => this.schemaFetches.delete(task));
  }

  #notifyUpdate() {
    if (!this.onUpdate) return;
    try {
      this.onUpdate(this.status(), this.steps);
    } catch {}
  }

  async #syncTargets() {
    const res = await this.#callCdp("Target.getTargets", {});
    const targetInfos = Array.isArray(res?.targetInfos) ? res.targetInfos : [];
    for (const t of targetInfos) {
      const isPage = t.type === "page" || t.type === "tab";
      if (t.targetId && t.url) {
        this.targetUrls.set(t.targetId, t.url);
      }
      if (
        isPage &&
        t.targetId &&
        RECORDABLE_URL_RE.test(t.url || "") &&
        !this.attachedTargets.has(t.targetId) &&
        !this.attachingTargets.has(t.targetId)
      ) {
        await this.#attachTarget(t.targetId);
      }
    }
  }

  async #attachTarget(targetId) {
    if (!this.active || !targetId || this.attachedTargets.has(targetId) || this.attachingTargets.has(targetId)) {
      return;
    }
    this.attachingTargets.add(targetId);
    try {
      const attached = await this.#callCdp("Target.attachToTarget", {
        targetId,
        flatten: true,
      });
      const cdpSessionId = attached?.sessionId;
      if (!cdpSessionId || !this.active) return;
      this.attachedTargets.set(targetId, cdpSessionId);
      this.sessionToTarget.set(cdpSessionId, targetId);

      await this.#callCdp("Page.enable", {}, cdpSessionId);
      await this.#callCdp("Runtime.enable", {}, cdpSessionId);
      await this.#callCdp("Network.enable", { maxPostDataSize: 8192 }, cdpSessionId).catch(() => {});
      await this.#callCdp(
        "Runtime.addBinding",
        { name: "__browseokayRecordEvent", executionContextName: "browseokay_recorder" },
        cdpSessionId,
      );
      await this.#callCdp(
        "Page.addScriptToEvaluateOnNewDocument",
        { source: RECORDER_SENSOR_SCRIPT, worldName: "browseokay_recorder" },
        cdpSessionId,
      );
      const tree = await this.#callCdp("Page.getFrameTree", {}, cdpSessionId);
      const frameId = tree?.frameTree?.frame?.id;
      if (frameId) {
        const world = await this.#callCdp(
          "Page.createIsolatedWorld",
          { frameId, worldName: "browseokay_recorder", grantUniveralAccess: false },
          cdpSessionId,
        );
        if (world?.executionContextId) {
          await this.#callCdp(
            "Runtime.evaluate",
            { contextId: world.executionContextId, expression: RECORDER_SENSOR_SCRIPT },
            cdpSessionId,
          );
        }
      }
    } catch {
      // Ignore targets that close or reject isolated world (e.g., restricted chrome://).
    } finally {
      this.attachingTargets.delete(targetId);
    }
  }
}

function shortHash(value) {
  return crypto.createHash("sha1").update(String(value)).digest("hex").slice(0, 12);
}

export function resolveControlSocketPath(sockPath) {
  return path.join(os.tmpdir(), `bk-rec-${shortHash(path.resolve(sockPath))}.sock`);
}

export function resolveTraceFilePath(sockPath, customOutput = "") {
  if (customOutput) return path.resolve(customOutput);
  const envState = (process.env.EGO_BROWSER_STATE_DIR || "").trim();
  const stateDir = envState
    ? path.resolve(envState)
    : path.join(path.dirname(path.resolve(sockPath)), "agent-state");
  fs.mkdirSync(stateDir, { recursive: true });
  return path.join(stateDir, "recording-latest.json");
}

function sendControlRequest(ctlSockPath, reqObj, timeoutMs = 6000) {
  return new Promise((resolve, reject) => {
    const sock = net.createConnection(ctlSockPath);
    sock.setEncoding("utf8");
    let buf = "";
    const timer = setTimeout(() => {
      sock.destroy();
      reject(new Error("Control socket request timed out"));
    }, timeoutMs);
    timer.unref?.();

    sock.on("connect", () => {
      sock.write(`${JSON.stringify(reqObj)}\n`);
    });
    sock.on("data", (chunk) => {
      buf += chunk;
      const nl = buf.indexOf("\n");
      if (nl !== -1) {
        clearTimeout(timer);
        const line = buf.slice(0, nl).trim();
        sock.end();
        try {
          resolve(JSON.parse(line));
        } catch (err) {
          reject(err);
        }
      }
    });
    sock.on("error", (err) => {
      clearTimeout(timer);
      reject(err);
    });
  });
}

async function runDaemon({ sockPath, ctlSockPath, traceFile, spaceId }) {
  try {
    fs.unlinkSync(ctlSockPath);
  } catch {}

  const writeSnapshot = (status, steps) => {
    if (!traceFile) return;
    try {
      fs.mkdirSync(path.dirname(traceFile), { recursive: true });
      fs.writeFileSync(
        traceFile,
        `${JSON.stringify({ ...status, steps: steps || [] }, null, 2)}\n`,
        "utf8",
      );
    } catch {}
  };

  const session = new UserRecordingSession({
    sockPath,
    traceFile,
    onUpdate: (status, steps) => writeSnapshot(status, steps),
  });

  const startInfo = await session.start(
    Number.isInteger(spaceId) && spaceId > 0 ? { spaceId } : {},
  );
  writeSnapshot(startInfo, session.steps);

  let server;
  let stopping = false;
  const shutdown = async () => {
    if (stopping) return;
    stopping = true;
    const trace = await session.stop().catch(() => session.status());
    writeSnapshot(trace, trace.steps || session.steps);
    try {
      server?.close();
    } catch {}
    try {
      fs.unlinkSync(ctlSockPath);
    } catch {}
    return trace;
  };

  server = net.createServer((client) => {
    client.setEncoding("utf8");
    let buf = "";
    client.on("data", async (chunk) => {
      buf += chunk;
      const nl = buf.indexOf("\n");
      if (nl === -1) return;
      const line = buf.slice(0, nl).trim();
      buf = buf.slice(nl + 1);
      let req;
      try {
        req = JSON.parse(line);
      } catch {
        client.end(`${JSON.stringify({ ok: false, error: "invalid_json" })}\n`);
        return;
      }
      if (req.cmd === "status") {
        client.end(`${JSON.stringify(session.status())}\n`);
        return;
      }
      if (req.cmd === "stop") {
        const trace = await shutdown();
        client.end(`${JSON.stringify(trace)}\n`);
        setTimeout(() => process.exit(0), 20).unref();
        return;
      }
      client.end(`${JSON.stringify({ ok: false, error: "unknown_cmd" })}\n`);
    });
  });

  await new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(ctlSockPath, resolve);
  });

  for (const sig of ["SIGINT", "SIGTERM"]) {
    process.on(sig, async () => {
      await shutdown();
      process.exit(0);
    });
  }
}

function parseRecordArgs(args) {
  const out = { sub: args[0] || "help", spaceId: undefined, output: "" };
  for (let i = 1; i < args.length; i++) {
    const a = args[i];
    if (a === "--space" && args[i + 1]) {
      const n = Number.parseInt(args[++i], 10);
      if (!Number.isInteger(n) || n <= 0) throw new Error("record: --space must be a positive integer");
      out.spaceId = n;
    } else if (a.startsWith("--space=")) {
      const n = Number.parseInt(a.slice("--space=".length), 10);
      if (!Number.isInteger(n) || n <= 0) throw new Error("record: --space must be a positive integer");
      out.spaceId = n;
    } else if (a === "--output" && args[i + 1]) {
      out.output = args[++i];
    } else if (a.startsWith("--output=")) {
      out.output = a.slice("--output=".length);
    } else if (a === "-h" || a === "--help") {
      out.sub = "help";
    } else {
      throw new Error(`record: unexpected argument: ${a}`);
    }
  }
  return out;
}

function printRecordHelp() {
  process.stdout.write(`Usage:
  browseokay record start [--space <id>] [--output <path>]
  browseokay record status
  browseokay record stop [--output <path>]
`);
}

export async function runRecordCommand(args, { defaultSocketPath, serverName }) {
  let opts;
  try {
    opts = parseRecordArgs(args);
  } catch (err) {
    process.stderr.write(`${err.message}\n`);
    printRecordHelp();
    return 2;
  }

  if (opts.sub === "help" || opts.sub === "--help" || opts.sub === "-h") {
    printRecordHelp();
    return 0;
  }

  const sockPath = defaultSocketPath(serverName);
  const ctlSockPath = resolveControlSocketPath(sockPath);

  if (opts.sub === "status") {
    try {
      const res = await sendControlRequest(ctlSockPath, { cmd: "status" }, 2000);
      process.stdout.write(`${JSON.stringify(res, null, 2)}\n`);
      return 0;
    } catch {
      process.stdout.write(`${JSON.stringify({ ok: true, active: false, stepCount: 0 }, null, 2)}\n`);
      return 0;
    }
  }

  if (opts.sub === "stop") {
    try {
      const res = await sendControlRequest(ctlSockPath, { cmd: "stop" }, 8000);
      if (opts.output) {
        const outPath = path.resolve(opts.output);
        fs.mkdirSync(path.dirname(outPath), { recursive: true });
        fs.writeFileSync(outPath, `${JSON.stringify(res, null, 2)}\n`, "utf8");
        res.traceFile = outPath;
      }
      process.stdout.write(`${JSON.stringify(res, null, 2)}\n`);
      return 0;
    } catch {
      const traceFile = resolveTraceFilePath(sockPath, opts.output);
      if (fs.existsSync(traceFile)) {
        try {
          const cached = JSON.parse(fs.readFileSync(traceFile, "utf8"));
          cached.ok = true;
          cached.recording = false;
          cached.active = false;
          process.stdout.write(`${JSON.stringify(cached, null, 2)}\n`);
          return 0;
        } catch {}
      }
      process.stdout.write(`${JSON.stringify({ ok: true, recording: false, active: false, stepCount: 0, steps: [] }, null, 2)}\n`);
      return 0;
    }
  }

  if (opts.sub === "start") {
    try {
      const existing = await sendControlRequest(ctlSockPath, { cmd: "status" }, 1000);
      if (existing?.active) {
        process.stdout.write(`${JSON.stringify({ ...existing, recording: true }, null, 2)}\n`);
        return 0;
      }
    } catch {
      // Not currently running; launch daemon.
    }

    const traceFile = resolveTraceFilePath(sockPath, opts.output);
    const daemonArgs = [
      fileURLToPath(import.meta.url),
      "--daemon",
      "--sock", sockPath,
      "--ctl", ctlSockPath,
      "--state", traceFile,
      ...(opts.spaceId ? ["--space", String(opts.spaceId)] : []),
    ];

    const child = spawn(process.execPath, daemonArgs, {
      detached: true,
      stdio: "ignore",
      env: process.env,
    });
    child.unref();

    const deadline = Date.now() + 5000;
    while (Date.now() < deadline) {
      await new Promise((r) => setTimeout(r, 80));
      try {
        const status = await sendControlRequest(ctlSockPath, { cmd: "status" }, 1000);
        if (status?.ok && status.active) {
          process.stdout.write(
            `${JSON.stringify({ ...status, recording: true, pid: child.pid }, null, 2)}\n`,
          );
          return 0;
        }
      } catch {
        // Keep polling until control socket listens.
      }
    }

    process.stderr.write("record: failed to start recording daemon within 5s\n");
    return 1;
  }

  process.stderr.write(`record: unknown subcommand: ${opts.sub}\n`);
  printRecordHelp();
  return 2;
}

if (
  process.argv[1] &&
  path.resolve(process.argv[1]) === fileURLToPath(import.meta.url) &&
  process.argv.includes("--daemon")
) {
  const getArg = (flag) => {
    const idx = process.argv.indexOf(flag);
    return idx >= 0 && process.argv[idx + 1] ? process.argv[idx + 1] : "";
  };
  const sockPath = getArg("--sock");
  const ctlSockPath = getArg("--ctl");
  const traceFile = getArg("--state");
  const spaceRaw = getArg("--space");
  const spaceId = spaceRaw ? Number.parseInt(spaceRaw, 10) : undefined;
  runDaemon({ sockPath, ctlSockPath, traceFile, spaceId }).catch((err) => {
    process.stderr.write(`record daemon error: ${err?.message || err}\n`);
    process.exit(1);
  });
}
