import test from 'node:test';
import assert from 'node:assert/strict';
import net from 'node:net';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import { BrowserContextBridge } from '../plugins/browser-context/channel-client.mjs';

const execFileAsync = promisify(execFile);

function createMockAgentSocketServer(sockPath, initialSnapshot) {
  const clients = new Set();
  const requests = [];
  const server = net.createServer((socket) => {
    socket.setEncoding('utf8');
    clients.add(socket);
    let buf = '';
    socket.on('data', (chunk) => {
      buf += chunk;
      let nl = buf.indexOf('\n');
      while (nl !== -1) {
        const line = buf.slice(0, nl).trim();
        buf = buf.slice(nl + 1);
        if (line) {
          const msg = JSON.parse(line);
          requests.push(msg);
          if (msg.m === 'subscribeBrowserEvents') {
            socket.write(
              `${JSON.stringify({
                id: msg.id,
                ok: true,
                result: { subscribed: true, snapshot: initialSnapshot },
              })}\n`,
            );
          } else if (msg.m === 'unsubscribeBrowserEvents') {
            socket.write(
              `${JSON.stringify({ id: msg.id, ok: true, result: { unsubscribed: true } })}\n`,
            );
          }
        }
        nl = buf.indexOf('\n');
      }
    });
    socket.on('close', () => clients.delete(socket));
    socket.on('error', () => clients.delete(socket));
  });

  return new Promise((resolve, reject) => {
    server.on('error', reject);
    server.listen(sockPath, () => {
      resolve({
        requests,
        clients,
        pushContextChanged(reason, data) {
          const frame = `${JSON.stringify({
            event: 'browser.contextChanged',
            reason,
            ts: Date.now(),
            data,
          })}\n`;
          for (const c of clients) {
            c.write(frame);
          }
        },
        close() {
          for (const c of clients) c.destroy();
          return new Promise((res) => server.close(() => res()));
        },
      });
    });
  });
}

function waitFor(predicate, timeoutMs = 3000) {
  const start = Date.now();
  return new Promise((resolve, reject) => {
    const tick = () => {
      if (predicate()) return resolve();
      if (Date.now() - start >= timeoutMs) return reject(new Error('waitFor timeout'));
      setTimeout(tick, 15);
    };
    tick();
  });
}

test('BrowserContextBridge receives initial snapshot, live updates, selections, and formats deterministically', async () => {
  const tmpDir = mkdtempSync(join(tmpdir(), 'bok-ctx-test-'));
  const sockPath = join(tmpDir, 'agent.sock');
  const server = await createMockAgentSocketServer(sockPath, {
    connected: true,
    spaceId: 8,
    spaceName: 'Workspace 8',
    ownership: 'user',
    url: 'https://example.com',
    title: 'Example Domain',
    tabs: [
      { index: 1, url: 'https://example.com', title: 'Example Domain', targetId: 't1', active: true },
      { index: 2, url: 'https://github.com', title: 'GitHub', targetId: 't2', active: false },
    ],
  });

  const bridge = new BrowserContextBridge({ sockPath, reconnectBaseMs: 50, reconnectMaxMs: 200 });
  const events = [];
  bridge.onChange((ev) => events.push(ev));
  bridge.start();

  try {
    await waitFor(() => bridge.connected && bridge.context?.spaceId === 8);
    assert.equal(bridge.context.tabs.length, 2);
    assert.equal(events[0]?.type, 'context');

    const ctxFollow1 = bridge.formatPromptContext('s1');
    const ctxFollow2 = bridge.formatPromptContext('s1');
    assert.equal(ctxFollow1, ctxFollow2, 'prompt context must be deterministic across calls');
    assert.match(ctxFollow1, /Active Browseokay Space: id=8 name="Workspace 8" ownership=user/);
    assert.match(ctxFollow1, /Active Tab: "Example Domain" \(https:\/\/example\.com\) \[targetId=t1\]/);

    // Push tab activation change
    server.pushContextChanged('tab_activated', {
      spaceId: 8,
      spaceName: 'Workspace 8',
      ownership: 'user',
      url: 'https://github.com',
      title: 'GitHub',
      tabs: [
        { index: 1, url: 'https://example.com', title: 'Example Domain', targetId: 't1', active: false },
        { index: 2, url: 'https://github.com', title: 'GitHub', targetId: 't2', active: true },
      ],
    });
    await waitFor(() => bridge.context?.url === 'https://github.com');
    const ctxUpdated = bridge.formatPromptContext('s1');
    assert.match(ctxUpdated, /Active Tab: "GitHub" \(https:\/\/github\.com\) \[targetId=t2\]/);
    assert.match(ctxUpdated, /browseokay read/);
    assert.match(ctxUpdated, /claimTaskSpace\(8\)/);
    assert.match(ctxUpdated, /task\.newPage\(\)/);
    assert.match(ctxUpdated, /taskSpace\(/);
    assert.equal(bridge.getEffectiveTab('s1')?.spaceId, 8);

    // Pinned tab selection
    const pinned = bridge.setSessionSelection('s1', { mode: 'pinned', targetId: 't1' });
    assert.equal(pinned.mode, 'pinned');
    assert.equal(pinned.url, 'https://example.com');
    const ctxPinned = bridge.formatPromptContext('s1');
    assert.match(ctxPinned, /Pinned Target Tab \(explicitly selected by user\): "Example Domain" \(https:\/\/example\.com\) \[targetId=t1\]/);

    // Off selection
    bridge.setSessionSelection('s1', { mode: 'off' });
    assert.equal(bridge.formatPromptContext('s1'), '');

    // Follow restores context
    bridge.setSessionSelection('s1', { mode: 'follow' });
    assert.match(bridge.formatPromptContext('s1'), /<browser_context>/);
  } finally {
    bridge.dispose();
    await server.close();
    rmSync(tmpDir, { recursive: true, force: true });
  }
});

test('BrowserContextBridge reconnects cleanly after socket server restart', async () => {
  const tmpDir = mkdtempSync(join(tmpdir(), 'bok-ctx-reconnect-'));
  const sockPath = join(tmpDir, 'agent.sock');
  const server1 = await createMockAgentSocketServer(sockPath, {
    connected: true,
    spaceId: 1,
    spaceName: 'S1',
    ownership: 'user',
    url: 'https://one.test',
    title: 'One',
    tabs: [{ index: 1, url: 'https://one.test', title: 'One', targetId: 't1', active: true }],
  });

  const bridge = new BrowserContextBridge({ sockPath, reconnectBaseMs: 50, reconnectMaxMs: 100 });
  bridge.start();
  let server2 = null;

  try {
    await waitFor(() => bridge.connected && bridge.context?.spaceId === 1);
    await server1.close();
    rmSync(sockPath, { force: true });
    await waitFor(() => !bridge.connected);

    server2 = await createMockAgentSocketServer(sockPath, {
      connected: true,
      spaceId: 2,
      spaceName: 'S2',
      ownership: 'user',
      url: 'https://two.test',
      title: 'Two',
      tabs: [{ index: 1, url: 'https://two.test', title: 'Two', targetId: 't2', active: true }],
    });

    await waitFor(() => bridge.connected && bridge.context?.spaceId === 2);
    assert.equal(bridge.context.title, 'Two');
  } finally {
    bridge.dispose();
    if (server2) await server2.close();
    rmSync(tmpDir, { recursive: true, force: true });
  }
});

test('launch.mjs --dump-config includes browseokay-browser-context and browseokay-brand plugins', async () => {
  const tmpDataDir = mkdtempSync(join(tmpdir(), 'bok-launch-dump-'));
  try {
    const launchPath = new URL('../launch.mjs', import.meta.url).pathname;
    const { stdout } = await execFileAsync(
      process.execPath,
      [launchPath, '--data-dir', tmpDataDir, '--dump-config'],
      { env: { ...process.env, BROWSEOKAY_AGENT_SOCK: join(tmpDataDir, 'agent.sock') } },
    );
    assert.match(stdout, /browseokay-browser-context/);
    assert.match(stdout, /browser-context\/index\.mjs/);
    assert.match(stdout, /browseokay-brand/);
    assert.match(stdout, /brand\/index\.mjs/);
    assert.match(stdout, /id: ui-brand-official[\s\S]*?disabled: true/);
  } finally {
    rmSync(tmpDataDir, { recursive: true, force: true });
  }
});

test('BrowserContextBridge.openUrlInActiveSpace opens a foreground tab via beginUserRecording + Target.createTarget', async () => {
  const tmpDir = mkdtempSync(join(tmpdir(), 'bok-ctx-openurl-'));
  const sockPath = join(tmpDir, 'agent.sock');
  const seenFrames = [];

  const server = net.createServer((socket) => {
    socket.setEncoding('utf8');
    let buf = '';
    socket.on('data', (chunk) => {
      buf += chunk;
      let nl = buf.indexOf('\n');
      while (nl !== -1) {
        const line = buf.slice(0, nl).trim();
        buf = buf.slice(nl + 1);
        nl = buf.indexOf('\n');
        if (!line) continue;
        const msg = JSON.parse(line);
        seenFrames.push(msg);
        if (msg.m === 'subscribeBrowserEvents') {
          socket.write(
            `${JSON.stringify({
              id: msg.id,
              ok: true,
              result: {
                subscribed: true,
                snapshot: {
                  connected: true,
                  spaceId: 57,
                  spaceName: 'Main',
                  ownership: 'user',
                  url: 'chrome://newtab',
                  title: 'New Tab',
                  tabs: [{ index: 1, url: 'chrome://newtab', title: 'New Tab', targetId: 't1', active: true }],
                },
              },
            })}\n`,
          );
        } else if (msg.m === 'beginUserRecording') {
          socket.write(
            `${JSON.stringify({ id: msg.id, ok: true, r: { ok: true, spaceId: 57, recording: true } })}\n`,
          );
        } else if (typeof msg.cdp === 'string') {
          const cdp = JSON.parse(msg.cdp);
          assert.equal(cdp.method, 'Target.createTarget');
          assert.equal(cdp.params?.url, 'https://atlas.okayok.ai/zh/skills?runtime=browseokay');
          socket.write(
            `${JSON.stringify({ cdp: JSON.stringify({ id: cdp.id, result: { targetId: 'tab-market-1' } }) })}\n`,
          );
        }
      }
    });
  });

  await new Promise((res, rej) => {
    server.on('error', rej);
    server.listen(sockPath, res);
  });

  const bridge = new BrowserContextBridge({ sockPath, reconnectBaseMs: 50, reconnectMaxMs: 100 });
  bridge.start();

  try {
    await waitFor(() => bridge.connected && bridge.context?.spaceId === 57);
    const out = await bridge.openUrlInActiveSpace('https://atlas.okayok.ai/zh/skills?runtime=browseokay');
    assert.deepEqual(out, {
      ok: true,
      spaceId: 57,
      targetId: 'tab-market-1',
      url: 'https://atlas.okayok.ai/zh/skills?runtime=browseokay',
    });
    assert.ok(seenFrames.some((f) => f.m === 'beginUserRecording'));
    assert.ok(seenFrames.some((f) => typeof f.cdp === 'string'));
    await waitFor(() => seenFrames.some((f) => f.m === 'endUserRecording'));
  } finally {
    bridge.dispose();
    await new Promise((res) => server.close(() => res()));
    rmSync(tmpDir, { recursive: true, force: true });
  }
});
