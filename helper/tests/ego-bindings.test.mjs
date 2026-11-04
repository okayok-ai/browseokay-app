/**
 * Phase 1 comparison-style tests: ego binding validation + fake channel behavior.
 * Same inputs → expected error_code / result shapes from native-bindings-api.md.
 */

import test from "node:test";
import assert from "node:assert/strict";
import os from "node:os";
import path from "node:path";
import fs from "node:fs";
import { startFakeAgentChannelServer } from "../fake-agent-channel-server.mjs";
import { connectAgentChannel } from "../agent-channel-client.mjs";
import { installEgoBindings } from "../ego-bindings.mjs";

async function withBindings(fn) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-agent-"));
  const socketPath = path.join(dir, "agent.sock");
  const fake = await startFakeAgentChannelServer({ socketPath });
  const client = await connectAgentChannel(socketPath);
  const installed = installEgoBindings(client, { currentVersion: "test" });
  try {
    await fn(installed.ego, client);
  } finally {
    installed.dispose();
    client.close();
    await fake.close();
    fs.rmSync(dir, { recursive: true, force: true });
  }
}

test("useTaskSpace is sync and rejects non-number (EGO_INVALID_ARGUMENT)", async () => {
  await withBindings(async (ego) => {
    assert.equal(ego.useTaskSpace(7), 7);
    assert.throws(() => ego.useTaskSpace("7"), (err) => {
      assert.equal(err.name, "TypeError");
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });
    assert.throws(() => ego.useTaskSpace(1, 2), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });
  });
});

test("listProfiles / createTaskSpace / listTabs happy path", async () => {
  await withBindings(async (ego) => {
    const profiles = await ego.listProfiles();
    assert.equal(profiles.profiles[0].id, "Default");
    const space = await ego.createTaskSpace("phase1-test");
    assert.equal(typeof space.id, "number");
    assert.equal(space.name, "phase1-test");
    ego.useTaskSpace(space.id);
    const tabs = await ego.listTabs();
    assert.equal(tabs.tabs[0].title, "Example Domain");
  });
});

test("task-scoped APIs resolve NOT_SELECTED without useTaskSpace after create sticky", async () => {
  // After createTaskSpace, fake server selects the space (like ego NodeClient).
  await withBindings(async (ego) => {
    const space = await ego.createTaskSpace("sticky");
    const tabs = await ego.listTabs();
    assert.ok(tabs.tabs);
    assert.equal(space.id, 1);
  });
});

test("snapshot rejects with error_code when no space", async () => {
  await withBindings(async (ego) => {
    await assert.rejects(() => ego.snapshot(), (err) => {
      assert.equal(err.error_code, "EGO_TASK_SPACE_NOT_SELECTED");
      return true;
    });
  });
});

test("sendCDPMessage arity + CDP push callback (event-loop bounce)", async () => {
  await withBindings(async (ego, client) => {
    const space = await ego.createTaskSpace("cdp");
    ego.useTaskSpace(space.id);
    const seen = [];
    ego.onCDPMessage = (msg) => seen.push(msg);
    ego.sendCDPMessage(JSON.stringify({ method: "Target.getTargets" }));
    await new Promise((r) => setTimeout(r, 30));
    assert.ok(seen.length >= 1);
    assert.throws(() => ego.sendCDPMessage(), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });
    void client;
  });
});

test("getBrowserVersion shape", async () => {
  await withBindings(async (ego) => {
    const v = await ego.getBrowserVersion();
    assert.equal(typeof v.currentVersion, "string");
    assert.equal(typeof v.updateAvailable, "boolean");
  });
});
