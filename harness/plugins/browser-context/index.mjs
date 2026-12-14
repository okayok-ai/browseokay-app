import os from 'node:os';
import { join } from 'node:path';
import { BrowserContextBridge } from './channel-client.mjs';
import { SiteSkillRegistry } from './site-skills.mjs';

export { BrowserContextBridge, normalizeBrowserContext } from './channel-client.mjs';
export { SiteSkillRegistry, parseSkillFrontmatter, normalizeHost, matchDomainPattern, computeSkillHealth } from './site-skills.mjs';

export const name = 'browseokay-browser-context';
export const inject = ['systemPrompt'];

const CONTEXT_PATH = '/browseokay/browser-context';
const EVENTS_PATH = '/browseokay/browser-context/events';
const SELECTION_PATH = '/browseokay/browser-context/selection';
const OPEN_URL_PATH = '/browseokay/browser-context/open-url';
const SKILLS_PATH = '/browseokay/browser-context/skills';
const SKILLS_INSTALLED_PATH = '/browseokay/browser-context/skills/installed';
const SKILL_INSTALL_PATH = '/browseokay/browser-context/skills/install';
const SKILL_UNINSTALL_PATH = '/browseokay/browser-context/skills/uninstall';
const SKILLS_REFRESH_PATH = '/browseokay/browser-context/skills/refresh';
const SKILL_HEALTH_PATH = '/browseokay/browser-context/skills/health';
const MAX_BODY_BYTES = 16 * 1024;
const SSE_KEEPALIVE_MS = 25_000;
const DEFAULT_SKILL_MARKETPLACE_URL = 'https://assets.atlas.okayok.ai/skills/browseokay/index.v1.json';

function resolveMarketplaceUrl() {
  if (process.env.BROWSEOKAY_SKILL_MARKETPLACE_URL === undefined) {
    return DEFAULT_SKILL_MARKETPLACE_URL;
  }
  const raw = String(process.env.BROWSEOKAY_SKILL_MARKETPLACE_URL || '').trim();
  if (!raw || raw === 'off' || raw === 'none') return '';
  return raw;
}

function sendJson(res, statusCode, payload, extraHeaders = {}) {
  res.statusCode = statusCode;
  res.setHeader('content-type', 'application/json; charset=utf-8');
  res.setHeader('cache-control', 'no-store');
  for (const [k, v] of Object.entries(extraHeaders)) {
    res.setHeader(k, v);
  }
  res.end(JSON.stringify(payload));
}

function readJsonBody(req) {
  return new Promise((resolve, reject) => {
    const chunks = [];
    let total = 0;
    let settled = false;
    req.on('data', (chunk) => {
      if (settled) return;
      const buf = Buffer.isBuffer(chunk) ? chunk : Buffer.from(String(chunk));
      total += buf.length;
      if (total > MAX_BODY_BYTES) {
        settled = true;
        reject(Object.assign(new Error('request body too large'), { statusCode: 413 }));
        req.destroy();
        return;
      }
      chunks.push(buf);
    });
    req.on('end', () => {
      if (settled) return;
      settled = true;
      const raw = Buffer.concat(chunks).toString('utf8').trim();
      if (!raw) {
        resolve({});
        return;
      }
      try {
        resolve(JSON.parse(raw));
      } catch {
        reject(Object.assign(new Error('invalid JSON body'), { statusCode: 400 }));
      }
    });
    req.on('error', (err) => {
      if (settled) return;
      settled = true;
      reject(err);
    });
  });
}

function querySessionId(req) {
  try {
    const parsed = new URL(String(req.url || '/'), 'http://localhost');
    return parsed.searchParams.get('sessionId') || '';
  } catch {
    return '';
  }
}

export function apply(ctx) {
  const sockPath = (process.env.BROWSEOKAY_AGENT_SOCK || '').trim();
  const bridge = new BrowserContextBridge({ sockPath, logger: ctx.logger });
  bridge.start();

  const dshHome = (process.env.DSH_HOME || '').trim();
  const bundledSkillDir = (process.env.DSH_BUNDLED_SKILL_DIR || '').trim();
  const siteSkills = new SiteSkillRegistry({
    userSkillsDir: dshHome ? join(dshHome, 'skills') : '',
    extraSkillDirs: [
      bundledSkillDir,
      join(os.homedir(), '.agents', 'skills'),
    ].filter(Boolean),
    marketplaceSeedPath: new URL('./marketplace-seed.json', import.meta.url).pathname,
    marketplaceCachePath: dshHome ? join(dshHome, 'skill-marketplace-cache.json') : '',
    healthFilePath: dshHome ? join(dshHome, 'skill-health.json') : '',
    marketplaceUrl: resolveMarketplaceUrl(),
    marketplaceBasePackageUrl: (process.env.BROWSEOKAY_SKILL_BASE_URL || '').trim(),
    marketplaceFile: (process.env.BROWSEOKAY_SKILL_MARKETPLACE_FILE || '').trim(),
    logger: ctx.logger,
  });

  const refreshTimer = siteSkills.marketplaceUrl
    ? setTimeout(() => {
        void siteSkills.refreshMarketplace();
      }, 2000)
    : null;
  refreshTimer?.unref?.();

  const buildSnapshot = (sessionId = '') => {
    const snap = bridge.getSnapshot(sessionId);
    const effectiveTab = bridge.getEffectiveTab(sessionId);
    const matchedSkills = effectiveTab?.url ? siteSkills.matchUrl(effectiveTab.url) : [];
    return {
      ...snap,
      matchedSkills,
    };
  };

  ctx.effect(() => () => {
    if (refreshTimer) clearTimeout(refreshTimer);
    siteSkills.dispose();
    bridge.dispose();
  }, 'browseokay-browser-context: bridge & site-skills');

  ctx.systemPrompt.context({
    name: 'browseokay:browser-context',
    order: 220,
    interpolate: false,
    text: (assembleCtx) => {
      const sessionId = assembleCtx?.agent?.session?.id || '';
      const browserPrompt = bridge.formatPromptContext(sessionId);
      if (!browserPrompt) return '';
      const effectiveTab = bridge.getEffectiveTab(sessionId);
      const skillPrompt = effectiveTab?.url
        ? siteSkills.formatMatchedSkillsPrompt(effectiveTab.url, {
            spaceId: effectiveTab?.spaceId ?? null,
          })
        : '';
      return skillPrompt ? `${browserPrompt}\n\n${skillPrompt}` : browserPrompt;
    },
  });

  ctx.inject(['webServer', 'connection'], (webCtx) => {
    const sseClients = new Set();

    const rejected = (req, res) => {
      const code = webCtx.connection.requestRejection(req);
      if (code === undefined) return false;
      res.statusCode = code;
      res.end();
      return true;
    };

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: CONTEXT_PATH,
          handler: (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'GET') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'GET' });
              return;
            }
            const sessionId = querySessionId(req);
            sendJson(res, 200, buildSnapshot(sessionId));
          },
        }),
      'browseokay-browser-context: GET context',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: EVENTS_PATH,
          handler: (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'GET') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'GET' });
              return;
            }
            const sessionId = querySessionId(req);

            res.statusCode = 200;
            res.setHeader('content-type', 'text/event-stream; charset=utf-8');
            res.setHeader('cache-control', 'no-cache, no-transform');
            res.setHeader('connection', 'keep-alive');
            res.setHeader('x-accel-buffering', 'no');
            res.flushHeaders?.();

            let closed = false;
            const sendSnapshot = () => {
              if (closed || res.writableEnded || res.destroyed) return;
              try {
                const payload = JSON.stringify(buildSnapshot(sessionId));
                res.write(`event: snapshot\ndata: ${payload}\n\n`);
              } catch {
                cleanup();
              }
            };

            const offBridge = bridge.onChange((detail) => {
              if (
                detail?.type === 'selection' &&
                sessionId &&
                detail.sessionId !== sessionId
              ) {
                return;
              }
              sendSnapshot();
            });
            const offSkills = siteSkills.onChange(() => {
              sendSnapshot();
            });

            const keepalive = setInterval(() => {
              if (closed || res.writableEnded || res.destroyed) return;
              try {
                res.write(': keepalive\n\n');
              } catch {
                cleanup();
              }
            }, SSE_KEEPALIVE_MS);
            keepalive.unref?.();

            const cleanup = () => {
              if (closed) return;
              closed = true;
              clearInterval(keepalive);
              offBridge();
              offSkills();
              sseClients.delete(cleanup);
              if (!res.writableEnded && !res.destroyed) {
                try {
                  res.end();
                } catch {
                  // Ignore socket close races.
                }
              }
            };

            sseClients.add(cleanup);
            req.on('close', cleanup);
            res.on('close', cleanup);
            sendSnapshot();
          },
        }),
      'browseokay-browser-context: GET events',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SELECTION_PATH,
          handler: async (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'POST') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'POST' });
              return;
            }
            let body;
            try {
              body = await readJsonBody(req);
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'invalid_request',
              });
              return;
            }
            const sessionId = typeof body?.sessionId === 'string' ? body.sessionId.trim() : '';
            if (!sessionId) {
              sendJson(res, 400, { ok: false, error: 'missing_session_id' });
              return;
            }
            try {
              const selection = bridge.setSessionSelection(sessionId, body);
              sendJson(res, 200, { ok: true, selection });
            } catch (err) {
              sendJson(res, 400, { ok: false, error: err?.message || 'invalid_selection' });
            }
          },
        }),
      'browseokay-browser-context: POST selection',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: OPEN_URL_PATH,
          handler: async (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'POST') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'POST' });
              return;
            }
            let body;
            try {
              body = await readJsonBody(req);
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'invalid_request',
              });
              return;
            }
            const rawUrl = typeof body?.url === 'string' ? body.url.trim() : '';
            let parsed;
            try {
              parsed = new URL(rawUrl);
            } catch {
              sendJson(res, 400, { ok: false, error: 'invalid_url' });
              return;
            }
            const host = parsed.hostname.toLowerCase();
            const isAllowedFirstParty =
              parsed.protocol === 'https:' &&
              (host === 'okayok.ai' || host.endsWith('.okayok.ai'));
            if (!isAllowedFirstParty) {
              sendJson(res, 400, { ok: false, error: 'disallowed_url' });
              return;
            }
            try {
              const result = await bridge.openUrlInActiveSpace(parsed.toString());
              sendJson(res, 200, result);
            } catch (err) {
              sendJson(res, err?.statusCode || 502, {
                ok: false,
                error: err?.message || 'open_url_failed',
              });
            }
          },
        }),
      'browseokay-browser-context: POST open-url',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SKILLS_PATH,
          handler: (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'GET') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'GET' });
              return;
            }
            let targetUrl = '';
            try {
              const parsed = new URL(String(req.url || '/'), 'http://localhost');
              targetUrl = (parsed.searchParams.get('url') || '').trim();
              if (!targetUrl) {
                const sessionId = parsed.searchParams.get('sessionId') || '';
                targetUrl = bridge.getEffectiveTab(sessionId)?.url || '';
              }
            } catch {
              targetUrl = '';
            }
            sendJson(res, 200, {
              ok: true,
              url: targetUrl,
              skills: targetUrl ? siteSkills.matchUrl(targetUrl) : [],
            });
          },
        }),
      'browseokay-browser-context: GET skills',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SKILL_INSTALL_PATH,
          handler: async (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'POST') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'POST' });
              return;
            }
            let body;
            try {
              body = await readJsonBody(req);
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'invalid_request',
              });
              return;
            }
            const skillName = typeof body?.name === 'string' ? body.name.trim() : '';
            if (!skillName) {
              sendJson(res, 400, { ok: false, error: 'missing_skill_name' });
              return;
            }
            try {
              const skill = await siteSkills.installMarketplaceSkill(skillName);
              sendJson(res, 200, { ok: true, skill });
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'install_failed',
              });
            }
          },
        }),
      'browseokay-browser-context: POST skills/install',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SKILLS_INSTALLED_PATH,
          handler: (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'GET') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'GET' });
              return;
            }
            sendJson(res, 200, {
              ok: true,
              skills: siteSkills.listInstalledSkills(),
            });
          },
        }),
      'browseokay-browser-context: GET skills/installed',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SKILL_UNINSTALL_PATH,
          handler: async (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'POST') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'POST' });
              return;
            }
            let body;
            try {
              body = await readJsonBody(req);
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'invalid_request',
              });
              return;
            }
            const skillName = typeof body?.name === 'string' ? body.name.trim() : '';
            if (!skillName) {
              sendJson(res, 400, { ok: false, error: 'missing_skill_name' });
              return;
            }
            try {
              const result = siteSkills.uninstallSkill(skillName);
              sendJson(res, 200, { ok: true, ...result });
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'uninstall_failed',
              });
            }
          },
        }),
      'browseokay-browser-context: POST skills/uninstall',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SKILLS_REFRESH_PATH,
          handler: async (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'POST') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'POST' });
              return;
            }
            const refreshed = await siteSkills.refreshMarketplace();
            sendJson(res, 200, { ok: true, refreshed });
          },
        }),
      'browseokay-browser-context: POST skills/refresh',
    );

    webCtx.effect(
      () =>
        webCtx.webServer.register({
          kind: 'exact',
          path: SKILL_HEALTH_PATH,
          handler: async (req, res) => {
            if (rejected(req, res)) return;
            if (req.method !== 'POST') {
              sendJson(res, 405, { ok: false, error: 'method_not_allowed' }, { allow: 'POST' });
              return;
            }
            let body;
            try {
              body = await readJsonBody(req);
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'invalid_request',
              });
              return;
            }
            const skillName = typeof body?.name === 'string' ? body.name.trim() : '';
            if (!skillName) {
              sendJson(res, 400, { ok: false, error: 'missing_skill_name' });
              return;
            }
            try {
              const health = siteSkills.recordSkillHealth(skillName, {
                ok: body?.ok !== false,
                error: typeof body?.error === 'string' ? body.error : '',
              });
              sendJson(res, 200, { ok: true, name: skillName, health });
            } catch (err) {
              sendJson(res, err?.statusCode || 400, {
                ok: false,
                error: err?.message || 'health_update_failed',
              });
            }
          },
        }),
      'browseokay-browser-context: POST skills/health',
    );

    webCtx.effect(
      () => () => {
        for (const closeClient of [...sseClients]) {
          closeClient();
        }
      },
      'browseokay-browser-context: close SSE streams',
    );
  });
}
