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

test("handOff lists agentDelegatedToUser and blocks commands with the reason key", async () => {
  await withBindings(async (ego) => {
    const space = await ego.createTaskSpace("handoff");
    ego.useTaskSpace(space.id);
    assert.equal(
      await ego.handOffTaskSpace(),
      `${space.id} has been handed off to the user.`,
    );
    const listed = await ego.listTaskSpaces();
    assert.equal(listed.taskSpaces[0].ownership, "agentDelegatedToUser");
    assert.equal(listed.taskSpaces[0].id, space.id);

    const tabs = await ego.listTabs();
    assert.equal(tabs.error_code, "EGO_TASK_SPACE_USER_IN_CONTROL");
    assert.equal(tabs.error, "manual_takeover");

    await assert.rejects(() => ego.snapshot(), (err) => {
      assert.equal(err.error_code, "EGO_TASK_SPACE_USER_IN_CONTROL");
      assert.equal(err.message, "manual_takeover");
      return true;
    });

    const cdpErrors = [];
    ego.onSendCDPMessageError = (message, code) => {
      cdpErrors.push([message, code]);
    };
    ego.sendCDPMessage(JSON.stringify({ id: 1, method: "Browser.getVersion" }));
    await new Promise((resolve) => setTimeout(resolve, 30));
    assert.deepEqual(cdpErrors, [
      ["The task is under user control.", "EGO_TASK_SPACE_USER_IN_CONTROL"],
    ]);

    assert.equal(
      await ego.takeOverTaskSpace(),
      `${space.id} has been taken over by the agent.`,
    );
    const after = await ego.listTaskSpaces();
    assert.equal(after.taskSpaces[0].ownership, "agent");
    const resumed = await ego.listTabs();
    assert.equal(resumed.tabs[0].title, "Example Domain");
  });
});

test("complete returns the space to the user and takeOver cannot resume it", async () => {
  await withBindings(async (ego) => {
    const space = await ego.createTaskSpace("done");
    ego.useTaskSpace(space.id);
    assert.equal(
      await ego.completeTaskSpace(),
      `${space.id} task space completed.`,
    );
    const listed = await ego.listTaskSpaces();
    assert.equal(listed.taskSpaces[0].ownership, "user");

    const takeover = await ego.takeOverTaskSpace();
    assert.equal(takeover.error_code, "EGO_TASK_SPACE_INACTIVE");
    assert.match(takeover.error, /Claim this task space before sending commands/);
    assert.equal((await ego.listTaskSpaces()).taskSpaces[0].ownership, "user");

    const claimed = await ego.claimTaskSpace(space.id);
    assert.equal(claimed.id, space.id);
    assert.equal((await ego.listTaskSpaces()).taskSpaces[0].ownership, "agent");
    ego.useTaskSpace(claimed.id);
    const tabs = await ego.listTabs();
    assert.ok(tabs.tabs);
  });
});

test("duplicate task space names use the ego name-in-use message", async () => {
  await withBindings(async (ego) => {
    await ego.createTaskSpace("checkout-flow");
    const again = await ego.createTaskSpace("checkout-flow");
    assert.equal(again.error_code, "EGO_TASK_SPACE_NAME_IN_USE");
    assert.match(again.error, /already exists/);
    assert.match(again.error, /checkout-flow/);
  });
});

test("showAgentGesture, markTaskSpaceError, deleteSpaces, and optional highlight label", async () => {
  await withBindings(async (ego) => {
    const space = await ego.createTaskSpace("gesture-test");
    ego.useTaskSpace(space.id);

    const hl = await ego.animationHighlightMouseToPosition(120, 240, "Click Sign in");
    assert.equal(hl, `${space.id} mouse highlight shown.`);

    const gesture = await ego.showAgentGesture({ type: "point", x: 120, y: 240 });
    assert.equal(gesture, `${space.id} agent gesture shown.`);

    assert.throws(() => ego.showAgentGesture("point"), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });

    const errRes = await ego.markTaskSpaceError("failed step");
    assert.equal(errRes, `${space.id} task space marked failed.`);

    const delRes = await ego.deleteSpaces({ ids: [space.id] });
    assert.deepEqual(delRes, { deleted: [space.id] });
  });
});

test("fillTotp supports 0 args, string, or { account } and rejects invalid args", async () => {
  await withBindings(async (ego) => {
    const space = await ego.createTaskSpace("totp-fill-test");
    ego.useTaskSpace(space.id);

    const r1 = await ego.fillTotp();
    assert.equal(r1.ok, true);
    assert.equal(r1.filled, true);
    assert.equal(r1.domain, "github.com");

    const r2 = await ego.fillTotp({ account: "alice" });
    assert.equal(r2.ok, true);
    assert.equal(r2.account, "alice");

    assert.throws(() => ego.fillTotp(123), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });
    assert.throws(() => ego.fillTotp(["alice"]), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });

    const c1 = await ego.getTotpCode();
    assert.equal(c1.ok, true);
    assert.equal(c1.code, "123456");
    assert.equal(c1.remainingSeconds, 25);
    assert.equal(c1.domain, "github.com");

    const c2 = await ego.getTotpCode({ account: "alice" });
    assert.equal(c2.ok, true);
    assert.equal(c2.account, "alice");

    assert.throws(() => ego.getTotpCode(123), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });
    assert.throws(() => ego.getTotpCode(["alice"]), (err) => {
      assert.equal(err.error_code, "EGO_INVALID_ARGUMENT");
      return true;
    });

    await ego.deleteSpaces({ ids: [space.id] });
  });
});
