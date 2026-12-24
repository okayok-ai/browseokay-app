#!/usr/bin/env node
import { spawn } from 'node:child_process';
import {
  chmodSync,
  existsSync,
  mkdirSync,
  readFileSync,
  realpathSync,
  writeFileSync,
} from 'node:fs';
import { createServer } from 'node:net';
import { delimiter, dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
let activeChild = null;
let shuttingDown = false;

function stopActiveChild(sig = 'SIGTERM') {
  shuttingDown = true;
  if (activeChild && !activeChild.killed) {
    try {
      activeChild.kill(sig);
    } catch {}
  }
}

function resolveHelperCliPath() {
  const candidates = [
    resolve(__dirname, '..', 'helper', 'cli.mjs'),
    resolve(dirname(process.execPath), 'cli.mjs'),
  ];
  return candidates.find((p) => existsSync(p)) || null;
}

function ensureHelperPathShims(dataDir) {
  const cliPath = resolveHelperCliPath();
  if (!cliPath) return null;
  const binDir = join(dataDir, 'bin');
  mkdirSync(binDir, { recursive: true });
  const names = ['browseokay', 'ego-browser'];
  for (const name of names) {
    if (process.platform === 'win32') {
      const cmdPath = join(binDir, `${name}.cmd`);
      writeFileSync(
        cmdPath,
        `@echo off\r\n"${process.execPath}" "${cliPath}" %*\r\n`,
        'utf8',
      );
    } else {
      const shPath = join(binDir, name);
      const q = (s) => `'${String(s).replace(/'/g, `'\\''`)}'`;
      writeFileSync(
        shPath,
        `#!/bin/sh\nexec ${q(process.execPath)} ${q(cliPath)} "$@"\n`,
        'utf8',
      );
      chmodSync(shPath, 0o755);
    }
  }
  return binDir;
}

function pickFreePort(host) {
  return new Promise((resolvePort, rejectPort) => {
    const server = createServer();
    server.unref();
    server.on('error', rejectPort);
    server.listen(0, host, () => {
      const address = server.address();
      const port = typeof address === 'object' && address ? address.port : 3080;
      server.close((err) => {
        if (err) rejectPort(err);
        else resolvePort(String(port));
      });
    });
  });
}

function resolveAgentStateDir(dataDir) {
  const envStateDir = (process.env.EGO_BROWSER_STATE_DIR || '').trim();
  const rawSock = (process.env.BROWSEOKAY_AGENT_SOCK || '').trim();
  const candidate = envStateDir
    ? resolve(envStateDir)
    : rawSock
      ? join(dirname(resolve(rawSock)), 'agent-state')
      : join(dataDir, 'agent-state');
  mkdirSync(candidate, { recursive: true });
  try {
    return realpathSync(candidate);
  } catch {
    return candidate;
  }
}

function buildRuntimePatch(basePatchPath, dataDir, agentStateDir) {
  const rawOverride = (process.env.BROWSEOKAY_AI_CHAT_MODEL || '').trim();
  const modelId = rawOverride.replace(/^cloud:(?:vercel-ai-gateway\/)?/, '').trim();
  const localPlugins = [
    {
      id: 'browseokay-brand',
      path: resolve(__dirname, 'plugins', 'brand', 'index.mjs'),
    },
    {
      id: 'browseokay-browser-context',
      path: resolve(__dirname, 'plugins', 'browser-context', 'index.mjs'),
    },
  ].filter((plugin) => existsSync(plugin.path));
  if (!modelId && !agentStateDir && localPlugins.length === 0) {
    return basePatchPath;
  }

  let yaml = readFileSync(basePatchPath, 'utf8');
  if (modelId) {
    if (!yaml.includes(`id: ${modelId}`)) {
      const entry =
        `          - id: ${modelId}\n` +
        `            name: ${modelId}\n` +
        `            contextWindow: 128000\n` +
        `            maxTokens: 8192\n`;
      yaml = yaml.replace(
        /(        models:\r?\n)/,
        `$1${entry}`,
      );
    }
    yaml = yaml.replace(
      /(- id: agent-default-model[\s\S]*?    model:\s*)([^\r\n]+)/,
      `$1${modelId}`,
    );
  }
  if (agentStateDir) {
    const userSkillsDir = join(dataDir, 'skills');
    mkdirSync(userSkillsDir, { recursive: true });
    let resolvedUserSkillsDir = userSkillsDir;
    try {
      resolvedUserSkillsDir = realpathSync(userSkillsDir);
    } catch {}
    yaml = yaml.trimEnd() + '\n\n' +
      `- id: sandbox-policy\n` +
      `  config:\n` +
      `    mode: !!js process.env.DSH_PERMISSION_MODE ?? 'workspace-write'\n` +
      `    workspaceRoot: !!js process.cwd()\n` +
      `    additionalWritableRoots:\n` +
      `      - ${JSON.stringify(agentStateDir)}\n` +
      `      - ${JSON.stringify(resolvedUserSkillsDir)}\n`;
  }
  if (localPlugins.length > 0) {
    yaml = yaml.trimEnd() + '\n\n- insert:\n';
    for (const plugin of localPlugins) {
      yaml += `    - id: ${plugin.id}\n` +
        `      name: ${JSON.stringify(plugin.path)}\n`;
    }
  }
  const outPath = join(dataDir, 'runtime.patch.yml');
  writeFileSync(outPath, yaml, 'utf8');
  return outPath;
}

async function ensureDshInstalled() {
  const dshEntry = resolve(__dirname, 'node_modules/@deepseek-ai/dsh/lib/bin.js');
  const dshBin = resolve(__dirname, 'node_modules/.bin/dsh');
  if (existsSync(dshEntry) || existsSync(dshBin)) {
    return { dshEntry, dshBin };
  }
  process.stdout.write('dsh status: installing\n');
  const npmCmd = process.platform === 'win32' ? 'npm.cmd' : 'npm';
  const code = await new Promise((resolveExit) => {
    const child = spawn(
      npmCmd,
      ['install', '--omit=dev', '--no-audit', '--no-fund'],
      {
        cwd: __dirname,
        env: process.env,
        stdio: 'inherit',
      },
    );
    activeChild = child;
    child.on('error', () => {
      activeChild = null;
      resolveExit(1);
    });
    child.on('exit', (exitCode) => {
      activeChild = null;
      resolveExit(exitCode ?? 1);
    });
  });
  if (shuttingDown) {
    process.exit(0);
  }
  if (code !== 0 || (!existsSync(dshEntry) && !existsSync(dshBin))) {
    process.stdout.write('dsh error: failed to install @deepseek-ai/dsh\n');
    process.exit(code || 1);
  }
  return { dshEntry, dshBin };
}

function parseArgs(argv) {
  const out = {
    port: process.env.BROWSEOKAY_HARNESS_PORT || '0',
    host: '127.0.0.1',
    dataDir: process.env.DSH_HOME || join(__dirname, '.dsh-data'),
    parentPid: 0,
    dumpConfig: false,
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--port' && argv[i + 1]) {
      out.port = argv[++i];
    } else if (a === '--host' && argv[i + 1]) {
      out.host = argv[++i];
    } else if (a === '--data-dir' && argv[i + 1]) {
      out.dataDir = resolve(argv[++i]);
    } else if (a === '--parent-pid' && argv[i + 1]) {
      const parsed = Number.parseInt(argv[++i], 10);
      if (Number.isFinite(parsed) && parsed > 0) {
        out.parentPid = parsed;
      }
    } else if (a === '--dump-config') {
      out.dumpConfig = true;
    }
  }
  return out;
}

function startParentWatchdog(parentPid) {
  if (!parentPid || parentPid <= 0) return;
  const timer = setInterval(() => {
    try {
      process.kill(parentPid, 0);
    } catch (err) {
      if (err && err.code === 'ESRCH') {
        clearInterval(timer);
        stopActiveChild('SIGTERM');
        setTimeout(() => process.exit(0), 250).unref();
      }
    }
  }, 1000);
  timer.unref();
}

async function main() {
  for (const sig of ['SIGINT', 'SIGTERM']) {
    process.on(sig, () => {
      stopActiveChild(sig);
    });
  }

  const opts = parseArgs(process.argv.slice(2));
  startParentWatchdog(opts.parentPid);
  mkdirSync(opts.dataDir, { recursive: true });

  const bundledSkillDir = resolve(__dirname, 'skills');

  const { dshEntry, dshBin } = await ensureDshInstalled();
  if (shuttingDown) {
    process.exit(0);
  }
  const basePatchPath = resolve(__dirname, 'browseokay.patch.yml');
  const agentStateDir = resolveAgentStateDir(opts.dataDir);
  const patchPath = buildRuntimePatch(basePatchPath, opts.dataDir, agentStateDir);

  if (!opts.dumpConfig && (!opts.port || opts.port === '0')) {
    opts.port = await pickFreePort(opts.host);
  }

  const dshArgs = ['--profile', 'web', '--patch', patchPath];
  if (opts.dumpConfig) {
    dshArgs.push('--dump-config');
  } else {
    dshArgs.push('--host', opts.host, '--port', String(opts.port), '--no-open');
  }

  const helperBinDir = ensureHelperPathShims(opts.dataDir);
  const env = {
    ...process.env,
    DSH_HOME: opts.dataDir,
    ...(process.env.NARB_DISABLE_NATIVE_CACHE === undefined
      ? { NARB_DISABLE_NATIVE_CACHE: '1' }
      : {}),
    ...(existsSync(bundledSkillDir) && !process.env.DSH_BUNDLED_SKILL_DIR
      ? { DSH_BUNDLED_SKILL_DIR: bundledSkillDir }
      : {}),
    ...(helperBinDir
      ? { PATH: `${helperBinDir}${delimiter}${process.env.PATH || ''}` }
      : {}),
  };

  const cmd = existsSync(dshEntry) ? process.execPath : dshBin;
  const args = existsSync(dshEntry) ? [dshEntry, ...dshArgs] : dshArgs;

  const child = spawn(cmd, args, {
    cwd: __dirname,
    env,
    stdio: 'inherit',
  });
  activeChild = child;

  child.on('exit', (code, signal) => {
    activeChild = null;
    if (shuttingDown) {
      process.exit(0);
      return;
    }
    if (signal) {
      process.kill(process.pid, signal);
      return;
    }
    process.exit(code ?? 0);
  });
}

main().catch((err) => {
  process.stdout.write(`dsh error: ${err?.message || String(err)}\n`);
  process.exit(1);
});
