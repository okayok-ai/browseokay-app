/**
 * D16 HTTPS smoke: createTaskSpace → https://example.com → title + full_page snapshot.
 * Expects Browseokay AgentChannel already listening (see launch-browseokay-smoke.sh).
 *
 * Default launch must inherit system proxy (no --no-proxy-server) so Clash fake-ip works.
 */
import path from "node:path";
import { pathToFileURL } from "node:url";
import fs from "node:fs";
import os from "node:os";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const helperRoot = path.join(here, "..", "helper");
const { connectAgentChannel } = await import(
  pathToFileURL(path.join(helperRoot, "agent-channel-client.mjs")).href
);
const { installEgoBindings } = await import(
  pathToFileURL(path.join(helperRoot, "ego-bindings.mjs")).href
);

const outDir = process.env.BROWSEOKAY_SMOKE_OUT || "/tmp/browseokay-d16-proxy-smoke";
fs.mkdirSync(outDir, { recursive: true });
const sock =
  process.env.BROWSEOKAY_AGENT_SOCK ||
  path.join(os.homedir(), "Library", "Application Support", "Browseokay", "agent.sock");

const results = [];
const ok = (name, detail) => {
  results.push({ name, ok: true, detail });
  console.log(
    "PASS",
    name,
    typeof detail === "string" ? detail : JSON.stringify(detail).slice(0, 300)
  );
};
const fail = (name, err) => {
  const detail =
    err instanceof Error ? `${err.message} [${err.error_code || ""}]` : String(err);
  results.push({ name, ok: false, detail });
  console.error("FAIL", name, detail);
};

/** Wait until active tab shows Example title (document load via proxy). */
async function waitTitle(ego, tries = 60, ms = 500) {
  for (let i = 0; i < tries; i++) {
    await new Promise((r) => setTimeout(r, ms));
    const tabs = await ego.listTabs();
    const t = tabs.tabs?.find((x) => x.active) || tabs.tabs?.[0];
    const title = t?.title || "";
    const url = t?.url || "";
    console.log(`https-wait ${i}`, JSON.stringify(title), url);
    if (url.includes("example.com") && /Example/i.test(title)) {
      return t;
    }
  }
  return null;
}

const client = await connectAgentChannel(sock);
const { ego, dispose } = installEgoBindings(client);

try {
  ok("getBrowserVersion", await ego.getBrowserVersion());
  const space = await ego.createTaskSpace(`d16-proxy-${Date.now()}`);
  ok("createTaskSpace", space);
  ego.useTaskSpace(space.id);

  ok("createTab-https", await ego.createTab("https://example.com/"));
  const tab = await waitTitle(ego);
  if (tab && /Example/i.test(tab.title || "")) {
    ok("page-ready-https", { title: tab.title, url: tab.url });
  } else {
    const tabs = await ego.listTabs();
    fail(
      "page-ready-https",
      new Error(`empty/missing Example title tabs=${JSON.stringify(tabs).slice(0, 500)}`)
    );
  }

  await new Promise((r) => setTimeout(r, 800));
  let snap = null;
  for (let i = 0; i < 30; i++) {
    snap = await ego.snapshot({ scope: "full_page", includeActionMarks: true });
    const len = (snap?.content || "").length;
    console.log(`snap ${i} len=${len} refs=${snap?.refs?.length || 0}`);
    if (len > 40 && /example/i.test(snap?.content || "")) break;
    await new Promise((r) => setTimeout(r, 600));
  }
  fs.writeFileSync(path.join(outDir, "d16-https-snapshot.json"), JSON.stringify(snap, null, 2));
  fs.writeFileSync(path.join(outDir, "d16-https-content.txt"), snap?.content || "");
  const len = (snap?.content || "").length;
  const refs = snap?.refs?.length || 0;
  if (len > 40 && /example/i.test(snap.content || "")) {
    ok("d16-https-snapshot", { len, refs, preview: snap.content.slice(0, 200) });
  } else {
    fail(
      "d16-https-snapshot",
      new Error(`len=${len} refs=${refs} content=${JSON.stringify(snap?.content || "").slice(0, 120)}`)
    );
  }
} finally {
  dispose();
  client.close();
}

const failed = results.filter((r) => !r.ok);
const summary = {
  verdict: failed.length ? "FAIL" : "PASS",
  failed: failed.length,
  results,
  proxyMode: process.env.BROWSEOKAY_PROXY_MODE || "inherit",
  envNote: process.env.D16_ENV_NOTE || "",
};
fs.writeFileSync(path.join(outDir, "results.json"), JSON.stringify(summary, null, 2));
console.log(JSON.stringify(summary, null, 2));
process.exit(failed.length ? 1 : 0);
