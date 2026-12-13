import { connectAgentChannel } from "./agent-channel-client.mjs";

export const READ_TAB_USAGE = `Usage:
  browseokay read [options]

Inspect the active user tab (or a specific tab) read-only and non-invasively
without showing an Agent takeover overlay or stealing user control.

Options:
  --space <id>         Read a specific Space ID (defaults to active Space)
  --target <targetId>  Read a specific targetId inside that Space
  --url <substr>       Match first tab whose URL contains <substr>
  --selector <css>     Scope text/links/tables extraction to CSS selector
  --max-chars <n>      Maximum extracted characters (default: 12000)
  --no-links           Omit extracted links
  --no-tables          Omit extracted tables
  --json               Print raw structured JSON instead of Markdown
  -h, --help           Show this help message
`;

const RECORDABLE_URL_RE = /^(https?:|file:|data:)/i;
const DEFAULT_MAX_CHARS = 12000;
const MIN_MAX_CHARS = 500;
const MAX_MAX_CHARS = 100000;

function clampMaxChars(value) {
  const n = Number(value);
  if (!Number.isFinite(n)) return DEFAULT_MAX_CHARS;
  return Math.max(MIN_MAX_CHARS, Math.min(MAX_MAX_CHARS, Math.trunc(n)));
}

function buildExtractExpression({ selector, maxChars, includeLinks, includeTables }) {
  const optsJson = JSON.stringify({
    selector: selector ? String(selector) : "",
    maxChars: clampMaxChars(maxChars),
    includeLinks: includeLinks !== false,
    includeTables: includeTables !== false,
  });

  return `(() => {
    const opts = ${optsJson};
    const root = opts.selector
      ? document.querySelector(opts.selector)
      : (document.querySelector("main, article, [role='main']") || document.body || document.documentElement);
    if (opts.selector && !root) {
      return { ok: false, error: "selector_not_found", selector: opts.selector, url: location.href, title: document.title };
    }
    const clean = (s) => String(s || "").replace(/\\r\\n?/g, "\\n").replace(/[ \\t]+/g, " ").replace(/\\n{3,}/g, "\\n\\n").trim();
    const rawText = clean(root ? (root.innerText || root.textContent || "") : "");
    const truncated = rawText.length > opts.maxChars;
    const text = truncated ? rawText.slice(0, opts.maxChars) : rawText;

    const headingScope = opts.selector ? root : (document.body || root);
    const headings = headingScope
      ? [...headingScope.querySelectorAll("h1, h2, h3")].slice(0, 40).map((h) => ({
          level: h.tagName.toLowerCase(),
          text: clean(h.innerText || h.textContent).slice(0, 140),
        })).filter((h) => h.text)
      : [];

    const links = opts.includeLinks && root
      ? [...root.querySelectorAll("a[href]")].map((a) => ({
          text: clean(a.innerText || a.textContent || a.getAttribute("aria-label")).slice(0, 100),
          href: a.href || a.getAttribute("href") || "",
        })).filter((l) => l.text && l.href && !l.href.startsWith("javascript:")).slice(0, 50)
      : [];

    const tables = opts.includeTables && root
      ? [...root.querySelectorAll("table")].slice(0, 5).map((tbl) => ({
          rows: [...tbl.querySelectorAll("tr")].slice(0, 20).map((tr) =>
            [...tr.querySelectorAll("th, td")].slice(0, 12).map((cell) => clean(cell.innerText || cell.textContent).slice(0, 120))
          ).filter((r) => r.some(Boolean)),
        })).filter((t) => t.rows.length > 0)
      : [];

    const selection = clean(typeof window.getSelection === "function" ? String(window.getSelection() || "") : "").slice(0, 1000);
    const metaDesc = clean(document.querySelector('meta[name="description"]')?.getAttribute("content") || "").slice(0, 400);

    return {
      ok: true,
      url: location.href,
      title: document.title || "",
      ...(metaDesc ? { metaDescription: metaDesc } : {}),
      ...(selection ? { selection } : {}),
      headings,
      text,
      truncated,
      charCount: rawText.length,
      links,
      tables,
    };
  })()`;
}

function createCdpHelper(client, spaceId, timeoutMs) {
  let nextId = 1000;
  const pending = new Map();

  const onCdp = (raw) => {
    let msg;
    try {
      msg = JSON.parse(String(raw));
    } catch {
      return;
    }
    if (msg && msg.id !== undefined && pending.has(msg.id)) {
      const entry = pending.get(msg.id);
      pending.delete(msg.id);
      clearTimeout(entry.timer);
      if (msg.error) {
        entry.reject(new Error(msg.error.message || JSON.stringify(msg.error)));
      } else {
        entry.resolve(msg.result);
      }
    }
  };

  client.on("cdp", onCdp);

  function callCdp(method, params = {}, sessionId) {
    const id = nextId++;
    const payload = { id, method, params };
    if (sessionId) payload.sessionId = sessionId;

    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        if (!pending.has(id)) return;
        pending.delete(id);
        reject(new Error(`CDP timeout after ${timeoutMs}ms: ${method}`));
      }, timeoutMs);
      timer.unref?.();
      pending.set(id, { resolve, reject, timer });
      try {
        client.sendCdp(JSON.stringify(payload), spaceId);
      } catch (err) {
        pending.delete(id);
        clearTimeout(timer);
        reject(err);
      }
    });
  }

  function dispose() {
    client.off("cdp", onCdp);
    for (const entry of pending.values()) {
      clearTimeout(entry.timer);
      entry.reject(new Error("CDP helper disposed"));
    }
    pending.clear();
  }

  return { callCdp, dispose };
}

function pickTab(ctx, { targetId, url }) {
  const tabs = Array.isArray(ctx?.tabs) ? ctx.tabs : [];
  if (targetId) {
    const exact = tabs.find((t) => t.targetId === targetId);
    if (exact) return exact;
  }
  if (url) {
    const q = String(url).toLowerCase();
    const byUrl = tabs.find((t) => String(t.url || "").toLowerCase().includes(q));
    if (byUrl) return byUrl;
  }
  return tabs.find((t) => t.active) || tabs[0] || null;
}

/**
 * Read the active (or specified) user tab non-invasively over an AgentChannelClient.
 * @param {import("./agent-channel-client.mjs").AgentChannelClient} client
 * @param {Record<string, unknown>} [options]
 */
export async function readActiveTab(client, options = {}) {
  if (options !== undefined && (typeof options !== "object" || options === null || Array.isArray(options))) {
    throw new TypeError("readActiveTab: options must be an object");
  }

  const timeoutMs =
    Number.isFinite(Number(options.timeoutMs)) && Number(options.timeoutMs) > 0
      ? Math.trunc(Number(options.timeoutMs))
      : 15000;

  const ctxArgs = {};
  if (options.spaceId !== undefined) {
    ctxArgs.spaceId = options.spaceId;
  }
  const ctx = await client.call("getActiveBrowserContext", [ctxArgs]);
  if (!ctx || !ctx.connected) {
    return { ok: false, error: "browser_not_connected" };
  }

  const spaceId = ctx.spaceId;
  const tab = pickTab(ctx, {
    targetId: typeof options.targetId === "string" ? options.targetId : "",
    url: typeof options.url === "string" ? options.url : "",
  });
  if (!tab || !tab.targetId) {
    return {
      ok: false,
      error: "no_target_tab",
      spaceId,
      url: ctx.url || "",
      title: ctx.title || "",
    };
  }

  const tabUrl = String(tab.url || "");
  if (!RECORDABLE_URL_RE.test(tabUrl)) {
    return {
      ok: false,
      error: "non_web_page",
      spaceId,
      targetId: tab.targetId,
      url: tabUrl,
      title: tab.title || "",
    };
  }

  const beginRes = await client.call("beginUserRecording", [{ spaceId }], { spaceId });
  const effectiveSpaceId = beginRes?.spaceId ?? spaceId;
  const cdp = createCdpHelper(client, effectiveSpaceId, timeoutMs);
  let sessionId = "";

  try {
    const attachRes = await cdp.callCdp("Target.attachToTarget", {
      targetId: tab.targetId,
      flatten: true,
    });
    sessionId = attachRes?.sessionId || "";
    if (!sessionId) {
      return {
        ok: false,
        error: "attach_failed",
        spaceId: effectiveSpaceId,
        targetId: tab.targetId,
        url: tabUrl,
        title: tab.title || "",
      };
    }

    const expression = buildExtractExpression({
      selector: options.selector,
      maxChars: options.maxChars,
      includeLinks: options.includeLinks,
      includeTables: options.includeTables,
    });

    const evalRes = await cdp.callCdp(
      "Runtime.evaluate",
      {
        expression,
        returnByValue: true,
        awaitPromise: false,
      },
      sessionId,
    );

    if (evalRes?.exceptionDetails) {
      return {
        ok: false,
        error: evalRes.exceptionDetails.text || "evaluate_exception",
        spaceId: effectiveSpaceId,
        targetId: tab.targetId,
        url: tabUrl,
        title: tab.title || "",
      };
    }

    const payload = evalRes?.result?.value;
    if (!payload || typeof payload !== "object") {
      return {
        ok: false,
        error: "empty_evaluate_result",
        spaceId: effectiveSpaceId,
        targetId: tab.targetId,
        url: tabUrl,
        title: tab.title || "",
      };
    }

    return {
      spaceId: effectiveSpaceId,
      targetId: tab.targetId,
      ...payload,
    };
  } finally {
    if (sessionId) {
      await Promise.race([
        cdp.callCdp("Target.detachFromTarget", { sessionId }).catch(() => {}),
        new Promise((r) => setTimeout(r, 250)),
      ]);
    }
    cdp.dispose();
    await client.call("endUserRecording", [{ spaceId: effectiveSpaceId }], {
      spaceId: effectiveSpaceId,
    }).catch(() => {});
  }
}

function parseReadArgs(argv) {
  const opts = {
    help: false,
    json: false,
    includeLinks: true,
    includeTables: true,
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === "-h" || a === "--help") {
      opts.help = true;
    } else if (a === "--json") {
      opts.json = true;
    } else if (a === "--no-links") {
      opts.includeLinks = false;
    } else if (a === "--no-tables") {
      opts.includeTables = false;
    } else if (a === "--space" && argv[i + 1]) {
      const n = Number.parseInt(argv[++i], 10);
      if (!Number.isInteger(n) || n <= 0) {
        throw new Error("read: --space requires a positive integer");
      }
      opts.spaceId = n;
    } else if (a.startsWith("--space=")) {
      const n = Number.parseInt(a.slice("--space=".length), 10);
      if (!Number.isInteger(n) || n <= 0) {
        throw new Error("read: --space requires a positive integer");
      }
      opts.spaceId = n;
    } else if (a === "--target" && argv[i + 1]) {
      opts.targetId = argv[++i];
    } else if (a.startsWith("--target=")) {
      opts.targetId = a.slice("--target=".length);
    } else if (a === "--url" && argv[i + 1]) {
      opts.url = argv[++i];
    } else if (a.startsWith("--url=")) {
      opts.url = a.slice("--url=".length);
    } else if (a === "--selector" && argv[i + 1]) {
      opts.selector = argv[++i];
    } else if (a.startsWith("--selector=")) {
      opts.selector = a.slice("--selector=".length);
    } else if (a === "--max-chars" && argv[i + 1]) {
      opts.maxChars = clampMaxChars(argv[++i]);
    } else if (a.startsWith("--max-chars=")) {
      opts.maxChars = clampMaxChars(a.slice("--max-chars=".length));
    } else {
      throw new Error(`read: unknown or incomplete option: ${a}`);
    }
  }
  return opts;
}

export function formatReadTabMarkdown(res) {
  if (!res || !res.ok) {
    return `Error: ${res?.error || "read_failed"} (${res?.url || "no url"})`;
  }
  const lines = [
    `# ${res.title || "(untitled)"}`,
    `URL: ${res.url}`,
    `Space: ${res.spaceId} | Target: ${res.targetId} | Chars: ${res.charCount}${res.truncated ? " (truncated)" : ""}`,
  ];
  if (res.metaDescription) {
    lines.push(`Description: ${res.metaDescription}`);
  }
  if (res.selection) {
    lines.push("", "## Selected Text", res.selection);
  }
  if (Array.isArray(res.headings) && res.headings.length > 0) {
    lines.push("", "## Headings");
    for (const h of res.headings) {
      lines.push(`- ${h.level}: ${h.text}`);
    }
  }
  lines.push("", "## Content", res.text || "(empty)");
  if (Array.isArray(res.tables) && res.tables.length > 0) {
    lines.push("", "## Tables");
    res.tables.forEach((tbl, idx) => {
      lines.push(`### Table ${idx + 1}`);
      for (const row of tbl.rows || []) {
        lines.push(`| ${row.join(" | ")} |`);
      }
    });
  }
  if (Array.isArray(res.links) && res.links.length > 0) {
    lines.push("", `## Links (${res.links.length})`);
    for (const link of res.links) {
      lines.push(`- [${link.text}](${link.href})`);
    }
  }
  return lines.join("\n");
}

export async function runReadCommand(argv, { defaultSocketPath, serverName }) {
  let opts;
  try {
    opts = parseReadArgs(argv);
  } catch (err) {
    process.stderr.write(`${err instanceof Error ? err.message : String(err)}\n`);
    process.stderr.write(READ_TAB_USAGE);
    return 2;
  }

  if (opts.help) {
    process.stdout.write(READ_TAB_USAGE);
    return 0;
  }

  const sockPath = defaultSocketPath(serverName);
  const client = await connectAgentChannel(sockPath);
  try {
    const result = await readActiveTab(client, opts);
    if (opts.json) {
      process.stdout.write(JSON.stringify(result, null, 2) + "\n");
    } else {
      process.stdout.write(formatReadTabMarkdown(result) + "\n");
    }
    return result.ok ? 0 : 1;
  } finally {
    client.close();
  }
}
