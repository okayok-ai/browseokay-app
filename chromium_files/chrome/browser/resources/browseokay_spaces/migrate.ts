// Copyright 2026 Okayok AI

interface DiscoveredBrowser {
  id: string;
  browserName: string;
  profileName: string;
  profileDir: string;
  keychainService: string;
  keychainAccount: string;
  kind: string;
  hasCookies: boolean;
  hasBookmarks: boolean;
  hasHistory: boolean;
}

interface ImportResult {
  ok: boolean;
  keychainDenied: boolean;
  cookiesImported: number;
  cookiesFailed: number;
  bookmarksImported: number;
  historyImported: number;
  error: string;
}

interface ExportResult {
  ok: boolean;
  cancelled: boolean;
  bookmarksExported: number;
  cookiesExported: number;
  settingsExported: boolean;
  outputDir: string;
  error: string;
}

interface AccountState {
  signedIn: boolean;
  busy: boolean;
  name: string;
  email: string;
}

declare global {
  interface Window {
    onBrowsersDiscovered?: (list: DiscoveredBrowser[]) => void;
    onImportBrowserDataResult?: (result: ImportResult) => void;
    onExportBrowserDataResult?: (result: ExportResult) => void;
    onMigrateAccountState?: (state: AccountState) => void;
  }

  namespace chrome {
    function send(message: string, args?: unknown[]): void;
  }
}

const SVG_NS = 'http://www.w3.org/2000/svg';

const params = new URLSearchParams(window.location.search);
const isOnboarding = params.get('onboarding') === '1';
const isExportMode =
    params.get('mode') === 'export' || window.location.hash === '#export';

const closeBtn = document.getElementById('closeBtn') as HTMLButtonElement;
const accountBtn = document.getElementById('accountBtn') as HTMLButtonElement;
const headingTitleEl = document.getElementById('headingTitle') as HTMLElement;
const headingSubEl = document.getElementById('headingSub') as HTMLElement;
const importPaneEl = document.getElementById('importPane') as HTMLElement;
const exportPaneEl = document.getElementById('exportPane') as HTMLElement;
const browserCardEl = document.getElementById('browserCard') as HTMLElement;
const scopeToggleBtn =
    document.getElementById('scopeToggleBtn') as HTMLButtonElement;
const scopePillsEl = document.getElementById('scopePills') as HTMLElement;
const pillCookies = document.getElementById('pillCookies') as HTMLButtonElement;
const pillBookmarks =
    document.getElementById('pillBookmarks') as HTMLButtonElement;
const pillHistory = document.getElementById('pillHistory') as HTMLButtonElement;

const rowExpBookmarks =
    document.getElementById('rowExpBookmarks') as HTMLButtonElement;
const rowExpSettings =
    document.getElementById('rowExpSettings') as HTMLButtonElement;
const rowExpCookies =
    document.getElementById('rowExpCookies') as HTMLButtonElement;

const statusPillEl = document.getElementById('statusPill') as HTMLElement;
const primaryBtn = document.getElementById('primaryBtn') as HTMLButtonElement;
const primaryBtnTextEl =
    document.getElementById('primaryBtnText') as HTMLElement;
const primaryBtnArrowEl =
    document.getElementById('primaryBtnArrow') as HTMLElement;

let browsers: DiscoveredBrowser[] = [];
const selectedIds = new Set<string>();
let importDone = false;

let wantCookies = true;
let wantBookmarks = true;
let wantHistory = false;

let expBookmarks = true;
let expSettings = true;
let expCookies = false;

let activeQueue: DiscoveredBrowser[] = [];
let aggCookies = 0;
let aggBookmarks = 0;
let aggHistory = 0;
let aggDenied = false;
const aggErrors: string[] = [];

function sendMessage(message: string, args: unknown[] = []) {
  // eslint-disable-next-line no-restricted-properties
  chrome.send(message, args);
}

function makeSvgUse(symbolId: string, cls: string): SVGSVGElement {
  const svg = document.createElementNS(SVG_NS, 'svg');
  svg.setAttribute('class', cls);
  svg.setAttribute('aria-hidden', 'true');
  const use = document.createElementNS(SVG_NS, 'use');
  use.setAttribute('href', `#${symbolId}`);
  svg.appendChild(use);
  return svg;
}

function iconIdForBrowser(id: string): string {
  const prefix = id.split(':')[0] || '';
  switch (prefix) {
    case 'chrome':
    case 'chrome_canary':
      return 'i-chrome';
    case 'chromium':
      return 'i-chromium';
    case 'safari':
      return 'i-safari';
    case 'arc':
      return 'i-arc';
    case 'edge':
      return 'i-edge';
    case 'brave':
      return 'i-brave';
    case 'ego':
      return 'i-ego';
    default:
      return 'i-globe';
  }
}

function shortBrowserLabel(item: DiscoveredBrowser): string {
  if (item.browserName === 'Google Chrome') {
    return 'Chrome';
  }
  if (item.browserName === 'Google Chrome Canary') {
    return 'Chrome Canary';
  }
  if (item.browserName === 'Microsoft Edge') {
    return 'Edge';
  }
  return item.browserName;
}

function showStatus(kind: 'ok' | 'warn' | 'err', text: string) {
  statusPillEl.className = `status-pill ${kind}`;
  statusPillEl.textContent = text;
}

function updatePrimaryState() {
  window.onMigrateAccountState = (state: AccountState) => {
  accountBtn.classList.remove('hidden');
  if (state.signedIn) {
    const label = state.name || state.email || '已登录';
    accountBtn.textContent = `${label} · 已登录`;
    accountBtn.disabled = true;
  } else {
    accountBtn.textContent = state.busy ? '正在登录…' : '登录 Browseokay 账号';
    accountBtn.disabled = state.busy;
  }
};

accountBtn.addEventListener('click', () => {
  sendMessage('startAccountSignIn', []);
});

sendMessage('getAccountState', []);

if (isExportMode) {
    primaryBtn.disabled = !(expBookmarks || expSettings || expCookies);
    return;
  }
  if (importDone) {
    primaryBtn.disabled = false;
    return;
  }
  primaryBtn.disabled =
      selectedIds.size === 0 || !(wantCookies || wantBookmarks || wantHistory);
}

function renderBrowsers() {
  browserCardEl.textContent = '';
  if (browsers.length === 0) {
    const empty = document.createElement('div');
    empty.className = 'card-empty';
    empty.textContent = '未检测到可导入的本地浏览器资料';
    browserCardEl.appendChild(empty);
    updatePrimaryState();
    return;
  }

  for (const item of browsers) {
    const row = document.createElement('button');
    row.type = 'button';
    row.className = 'glass-row';
    const checked = selectedIds.has(item.id);
    row.setAttribute('aria-pressed', String(checked));

    const left = document.createElement('span');
    left.className = 'row-left';

    const tile = document.createElement('span');
    tile.className = 'browser-tile';
    tile.appendChild(makeSvgUse(iconIdForBrowser(item.id), 'browser-icon'));

    const title = document.createElement('span');
    title.className = 'row-title';
    title.textContent = shortBrowserLabel(item);

    left.appendChild(tile);
    left.appendChild(title);

    const right = document.createElement('span');
    right.className = 'row-right';

    if (item.profileName && item.profileName !== 'Default') {
      const chip = document.createElement('span');
      chip.className = 'profile-chip';
      chip.textContent = item.profileName;
      right.appendChild(chip);
    }

    const chk = document.createElement('span');
    chk.className = checked ? 'checkbox checked' : 'checkbox';
    chk.appendChild(makeSvgUse('i-check', 'chk-icon'));
    right.appendChild(chk);

    row.appendChild(left);
    row.appendChild(right);

    row.addEventListener('click', () => {
      if (selectedIds.has(item.id)) {
        selectedIds.delete(item.id);
      } else {
        selectedIds.add(item.id);
      }
      renderBrowsers();
      updatePrimaryState();
    });

    browserCardEl.appendChild(row);
  }

  updatePrimaryState();
}

function pumpNextImport() {
  const next = activeQueue.shift();
  if (!next) {
    primaryBtn.disabled = false;
    primaryBtnArrowEl.classList.remove('hidden');
    if (aggDenied && aggBookmarks === 0 && aggHistory === 0) {
      primaryBtnTextEl.textContent = '重新授权并导入';
      showStatus(
          'warn',
          'macOS 钥匙串授权被拒绝，未能读取登录态；可在重新点击后选择「允许」。');
      return;
    }
    importDone = true;
    primaryBtnTextEl.textContent = isOnboarding ? '开始使用' : '完成';
    const summary =
        `已导入 ${aggCookies} 个登录态 Cookie、${aggBookmarks} 条书签` +
        (aggHistory > 0 ? `、${aggHistory} 条历史记录` : '');
    if (aggDenied) {
      showStatus(
          'warn',
          `钥匙串未授权（已跳过加密 Cookie）；${summary}。`);
    } else if (aggErrors.length > 0 && aggCookies === 0 && aggBookmarks === 0) {
      showStatus('err', aggErrors[0]!);
    } else {
      showStatus('ok', summary);
    }
    return;
  }

  sendMessage('importBrowserData', [{
    browserName: next.browserName,
    profileDir: next.profileDir,
    kind: next.kind,
    keychainService: next.keychainService,
    keychainAccount: next.keychainAccount,
    importCookies: wantCookies && next.hasCookies,
    importBookmarks: wantBookmarks && next.hasBookmarks,
    importHistory: wantHistory && next.hasHistory,
  }]);
}

window.onBrowsersDiscovered = (list: DiscoveredBrowser[]) => {
  browsers = Array.isArray(list) ? list : [];
  selectedIds.clear();
  if (browsers.length > 0) {
    selectedIds.add(browsers[0]!.id);
  }
  renderBrowsers();
};

window.onImportBrowserDataResult = (res: ImportResult) => {
  aggCookies += res.cookiesImported || 0;
  aggBookmarks += res.bookmarksImported || 0;
  aggHistory += res.historyImported || 0;
  if (res.keychainDenied) {
    aggDenied = true;
  }
  if (!res.ok && res.error) {
    aggErrors.push(res.error);
  }
  pumpNextImport();
};

window.onExportBrowserDataResult = (res: ExportResult) => {
  primaryBtn.disabled = false;
  primaryBtnTextEl.textContent = '导出数据';
  primaryBtnArrowEl.classList.remove('hidden');
  if (res.cancelled) {
    return;
  }
  if (!res.ok) {
    showStatus('err', `导出失败：${res.error || '未知错误'}`);
    return;
  }
  const parts: string[] = [];
  if (expBookmarks) {
    parts.push(`${res.bookmarksExported} 条书签`);
  }
  if (res.settingsExported) {
    parts.push('偏好设置');
  }
  if (expCookies) {
    parts.push(`${res.cookiesExported} 个 Cookie`);
  }
  showStatus('ok', `已导出 ${parts.join('、')} 到 ${res.outputDir}`);
};

window.onMigrateAccountState = (state: AccountState) => {
  accountBtn.classList.remove('hidden');
  if (state.signedIn) {
    const label = state.name || state.email || '已登录';
    accountBtn.textContent = `${label} · 已登录`;
    accountBtn.disabled = true;
  } else {
    accountBtn.textContent = state.busy ? '正在登录…' : '登录 Browseokay 账号';
    accountBtn.disabled = state.busy;
  }
};

accountBtn.addEventListener('click', () => {
  sendMessage('startAccountSignIn', []);
});

sendMessage('getAccountState', []);

if (isExportMode) {
  importPaneEl.classList.add('hidden');
  exportPaneEl.classList.remove('hidden');
  headingTitleEl.textContent = '';
  headingTitleEl.appendChild(document.createTextNode('导出 '));
  const bw = document.createElement('span');
  bw.className = 'brand-word';
  bw.textContent = 'Browseokay';
  headingTitleEl.appendChild(bw);
  headingTitleEl.appendChild(document.createTextNode(' 数据'));
  headingSubEl.textContent =
      '将当前个人资料的书签、设置或站点 Cookie 导出到指定文件夹备份。';
  primaryBtnTextEl.textContent = '导出数据';
} else {
  sendMessage('discoverBrowsers', []);
}

closeBtn.addEventListener('click', () => {
  sendMessage('closeMigrateDialog', []);
});

window.addEventListener('keydown', (e: KeyboardEvent) => {
  if (e.key === 'Escape') {
    sendMessage('closeMigrateDialog', []);
  }
});

scopeToggleBtn.addEventListener('click', () => {
  scopePillsEl.classList.toggle('hidden');
});

function bindScopePill(
    btn: HTMLButtonElement,
    getter: () => boolean,
    setter: (v: boolean) => void) {
  btn.addEventListener('click', () => {
    const next = !getter();
    setter(next);
    btn.classList.toggle('active', next);
    btn.setAttribute('aria-pressed', String(next));
    updatePrimaryState();
  });
}

bindScopePill(pillCookies, () => wantCookies, (v) => {
  wantCookies = v;
});
bindScopePill(pillBookmarks, () => wantBookmarks, (v) => {
  wantBookmarks = v;
});
bindScopePill(pillHistory, () => wantHistory, (v) => {
  wantHistory = v;
});

function bindExportRow(
    btn: HTMLButtonElement,
    getter: () => boolean,
    setter: (v: boolean) => void) {
  btn.addEventListener('click', () => {
    const next = !getter();
    setter(next);
    btn.setAttribute('aria-pressed', String(next));
    const chk = btn.querySelector('.checkbox');
    if (chk) {
      chk.classList.toggle('checked', next);
    }
    updatePrimaryState();
  });
}

bindExportRow(rowExpBookmarks, () => expBookmarks, (v) => {
  expBookmarks = v;
});
bindExportRow(rowExpSettings, () => expSettings, (v) => {
  expSettings = v;
});
bindExportRow(rowExpCookies, () => expCookies, (v) => {
  expCookies = v;
});

primaryBtn.addEventListener('click', () => {
  window.onMigrateAccountState = (state: AccountState) => {
  accountBtn.classList.remove('hidden');
  if (state.signedIn) {
    const label = state.name || state.email || '已登录';
    accountBtn.textContent = `${label} · 已登录`;
    accountBtn.disabled = true;
  } else {
    accountBtn.textContent = state.busy ? '正在登录…' : '登录 Browseokay 账号';
    accountBtn.disabled = state.busy;
  }
};

accountBtn.addEventListener('click', () => {
  sendMessage('startAccountSignIn', []);
});

sendMessage('getAccountState', []);

if (isExportMode) {
    primaryBtn.disabled = true;
    primaryBtnTextEl.textContent = '正在导出…';
    primaryBtnArrowEl.classList.add('hidden');
    statusPillEl.className = 'status-pill hidden';
    sendMessage('exportBrowserData', [{
      includeBookmarks: expBookmarks,
      includeSettings: expSettings,
      includeCookies: expCookies,
    }]);
    return;
  }

  if (importDone) {
    sendMessage('finishOnboarding', []);
    return;
  }

  activeQueue = browsers.filter((b) => selectedIds.has(b.id));
  if (activeQueue.length === 0) {
    return;
  }
  aggCookies = 0;
  aggBookmarks = 0;
  aggHistory = 0;
  aggDenied = false;
  aggErrors.length = 0;
  statusPillEl.className = 'status-pill hidden';
  primaryBtn.disabled = true;
  primaryBtnTextEl.textContent = '正在导入…';
  primaryBtnArrowEl.classList.add('hidden');
  pumpNextImport();
});
