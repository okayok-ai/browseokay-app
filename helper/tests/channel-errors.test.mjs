/**
 * Channel failure semantics required by native-bindings-api.md and the helper
 * integration acceptance:
 *   - configurable RPC timeout -> EGO_OPERATION_FAILED
 *   - host disconnect -> every pending request rejects with
 *     EGO_TASK_HOST_DISCONNECTED (snapshot keeps the original code)
 *   - dead CDP channel -> EGO_CDP_CHANNEL_UNAVAILABLE (callback when
 *     registered, TypeError otherwise)
 *   - native callbacks bounce through the event loop (macrotask)
 */

import test from "node:test";
import assert from "node:assert/strict";
import os from "node:os";
import path from "node:path";
import fs from "node:fs";
import { startFakeAgentChannelServer } from "../fake-agent-channel-server.mjs";
import {
  connectAgentChannel,
  resolveRpcTimeoutMs,
} from "../agent-channel-client.mjs";
import { installEgoBindings } from "../ego-bindings.mjs";

async function withServer(options, fn) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "bk-chan-"));
  const socketPath = path.join(dir, "agent.sock");
  const fake = await startFakeAgentChannelServer({ socketPath, ...options });
  try {
    await fn(fake, socketPath);
  } finally {
    await fake.close();
    fs.rmSync(dir, { recursive: true, force: true });
  }
}

function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

test("RPC timeout defaults to 30s and is configurable via env/options", () => {
  assert.equal(resolveRpcTimeoutMs(undefined, {}), 30_000);
  assert.equal(
    resolveRpcTimeoutMs(undefined, { BROWSEOKAY_RPC_TIMEOUT_MS: "1234" }),
    1234,
  );
  assert.equal(
    resolveRpcTimeoutMs(undefined, { EGO_BROWSER_RESPONSE_TIMEOUT_MS: "777" }),
    777,
  );
  assert.equal(
    resolveRpcTimeoutMs(undefined, { BROWSEOKAY_RPC_TIMEOUT_MS: "not-a-number" }),
    30_000,
  );
  assert.equal(resolveRpcTimeoutMs(50, { BROWSEOKAY_RPC_TIMEOUT_MS: "1234" }), 50);
});

test("timed-out RPC rejects with EGO_OPERATION_FAILED", async () => {
  await withServer({ responseDelayMs: 250 }, async (_fake, socketPath) => {
    const client = await connectAgentChannel(socketPath, { timeoutMs: 40 });
    try {
      await assert.rejects(
        () => client.call("listTabs"),
        (error) => {
          assert.equal(error.error_code, "EGO_OPERATION_FAILED");
          assert.match(error.message, /timed out after 40ms: listTabs/);
          return true;
        },
      );
    } finally {
      client.close();
    }
  });
});

test("host disconnect rejects every pending RPC with EGO_TASK_HOST_DISCONNECTED", async () => {
  await withServer(
    { responseDelayMs: 5000, holdMethods: ["listTabs", "listProfiles"] },
    async (fake, socketPath) => {
      const client = await connectAgentChannel(socketPath);
      try {
        const first = client.call("listTabs");
        const second = client.call("listProfiles");
        await sleep(30);
        fake.dropConnections();

        for (const pending of [first, second]) {
          await assert.rejects(pending, (error) => {
            assert.equal(error.error_code, "EGO_TASK_HOST_DISCONNECTED");
            assert.match(error.message, /disconnected/i);
            return true;
          });
        }
        // New calls after the disconnect fail the same way instead of hanging.
        await assert.rejects(() => client.call("listTabs"), (error) => {
          assert.equal(error.error_code, "EGO_TASK_HOST_DISCONNECTED");
          return true;
        });
      } finally {
        client.close();
      }
    },
  );
});

test("snapshot pending at disconnect keeps EGO_TASK_HOST_DISCONNECTED", async () => {
  await withServer({ holdMethods: ["snapshot"] }, async (fake, socketPath) => {
    const client = await connectAgentChannel(socketPath);
    const installed = installEgoBindings(client, { currentVersion: "test" });
    try {
      const space = await installed.ego.createTaskSpace("disconnect-snapshot");
      installed.ego.useTaskSpace(space.id);
      const pendingSnapshot = installed.ego.snapshot();
      await sleep(30);
      fake.dropConnections();
      await assert.rejects(pendingSnapshot, (error) => {
        // Must not be downgraded to EGO_SNAPSHOT_FAILED.
        assert.equal(error.error_code, "EGO_TASK_HOST_DISCONNECTED");
        return true;
      });
    } finally {
      installed.dispose();
      client.close();
    }
  });
});

test("disconnect rejects pending even when the RPC timeout is shorter", async () => {
  await withServer({ holdMethods: ["listTabs"] }, async (fake, socketPath) => {
    const client = await connectAgentChannel(socketPath, { timeoutMs: 30_000 });
    try {
      const pending = client.call("listTabs");
      await sleep(20);
      fake.dropConnections();
      await assert.rejects(pending, (error) => {
        assert.equal(error.error_code, "EGO_TASK_HOST_DISCONNECTED");
        return true;
      });
    } finally {
      client.close();
    }
  });
});

test("sendCDPMessage on a dead channel reports EGO_CDP_CHANNEL_UNAVAILABLE", async () => {
  await withServer({}, async (_fake, socketPath) => {
    const client = await connectAgentChannel(socketPath);
    const installed = installEgoBindings(client);
    try {
      client.close();
      const errors = [];
      installed.ego.onSendCDPMessageError = (message, code) => {
        errors.push([message, code]);
      };
      // Callback registered: the documented local send-failure path is used.
      assert.equal(installed.ego.sendCDPMessage("{}"), undefined);
      await sleep(10);
      assert.equal(errors.length, 1);
      assert.equal(errors[0][1], "EGO_CDP_CHANNEL_UNAVAILABLE");
      assert.match(errors[0][0], /CDP channel is not connected/);

      // No callback: the documented TypeError surfaces instead of a silent drop.
      installed.ego.onSendCDPMessageError = null;
      assert.throws(
        () => installed.ego.sendCDPMessage("{}"),
        (error) => {
          assert.ok(error instanceof TypeError);
          assert.equal(error.error_code, "EGO_CDP_CHANNEL_UNAVAILABLE");
          return true;
        },
      );
    } finally {
      installed.dispose();
      client.close();
    }
  });
});

test("native CDP callbacks run in a macrotask, not a microtask", async () => {
  await withServer({}, async (_fake, socketPath) => {
    const client = await connectAgentChannel(socketPath);
    const installed = installEgoBindings(client);
    try {
      const order = [];
      installed.ego.onCDPMessage = (message) => order.push(`cb:${message}`);
      // Simulate a push from the browser channel.
      client.emit("cdp", "payload");
      // Microtasks must run first; the native callback waits for the loop.
      await Promise.resolve();
      assert.deepEqual(order, []);
      await new Promise((resolve) => setImmediate(resolve));
      assert.deepEqual(order, ["cb:payload"]);
    } finally {
      installed.dispose();
      client.close();
    }
  });
});

test("createTaskSpace rejects explicit null/undefined profileId with TypeError", async () => {
  await withServer({}, async (fake, socketPath) => {
    const client = await connectAgentChannel(socketPath);
    const installed = installEgoBindings(client);
    try {
      for (const profileId of [null, undefined, 7, {}]) {
        assert.throws(
          () => installed.ego.createTaskSpace("null-profile", profileId),
          (error) => {
            assert.ok(error instanceof TypeError);
            assert.equal(error.error_code, "EGO_INVALID_ARGUMENT");
            assert.match(error.message, /profileId must be string/);
            return true;
          },
        );
      }
      // Rejected validation must not reach the browser.
      assert.equal(fake.spaces.size, 0);
      // Explicit empty string is allowed (active/last-used profile).
      const space = await installed.ego.createTaskSpace("empty-profile", "");
      assert.equal(typeof space.id, "number");
    } finally {
      installed.dispose();
      client.close();
    }
  });
});

test("dispose rejects pending RPCs with EGO_TASK_HOST_DISCONNECTED", async () => {
  await withServer({ holdMethods: ["listTabs"] }, async (_fake, socketPath) => {
    const client = await connectAgentChannel(socketPath);
    const installed = installEgoBindings(client);
    try {
      const pending = installed.ego.listTabs();
      await sleep(20);
      installed.dispose();
      client.close();
      await assert.rejects(pending, (error) => {
        assert.equal(error.error_code, "EGO_TASK_HOST_DISCONNECTED");
        return true;
      });
      assert.equal(globalThis.ego, undefined);
    } finally {
      client.close();
    }
  });
});
