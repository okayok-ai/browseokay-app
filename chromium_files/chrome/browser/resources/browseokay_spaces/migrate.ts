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

declare global {
  interface Window {
    onBrowsersDiscovered?: (list: DiscoveredBrowser[]) => void;
    onImportBrowserDataResult?: (result: ImportResult) => void;
    onExportBrowserDataResult?: (result: ExportResult) => void;
  }

  namespace chrome {
    function send(message: string, args?: unknown[]): void;
  }
}

const params = new URLSearchParams(window.location.search);
const isOnboarding = params.get('onboarding') === '1';

const heroBadgeEl = document.getElementById('heroBadge') as HTMLElement;
const heroTitleEl = document.getElementById('heroTitle') as HTMLElement;
const heroSubEl = document.getElementById('heroSub') as HTMLElement;
const modeTabsEl = document.getElementById('modeTabs') as HTMLElement;
const tabImportBtn = document.getElementById('tabImport') as HTMLButtonElement;
const tabExportBtn = document.getElementById('tabExport') as HTMLButtonElement;
const panelImportEl = document.getElementById('panelImport') as HTMLElement;
const panelExportEl = document.getElementById('panelExport') as HTMLElement;
const browserListEl = document.getElementById('browserList') as HTMLElement;
const refreshBtn = document.getElementById('refreshBrowsersBtn') as HTMLButtonElement;
const chkCookies = document.getElementById('chkCookies') as HTMLInputElement;
const chkBookmarks = document.getElementById('chkBookmarks') as HTMLInputElement;
const chkHistory = document.getElementById('chkHistory') as HTMLInputElement;
const importResultEl = document.getElementById('importResult') as HTMLElement;
const skipBtn = document.getElementById('skipBtn') as HTMLButtonElement;
const importBtn = document.getElementById('importBtn') as HTMLButtonElement;

const expBookmarks = document.getElementById('expBookmarks') as HTMLInputElement;
const expSettings = document.getElementById('expSettings') as HTMLInputElement;
const expCookies = document.getElementById('expCookies') as HTMLInputElement;
const exportResultEl = document.getElementById('exportResult') as HTMLElement;
const exportBtn = document.getElementById('exportBtn') as HTMLButtonElement;

let browsers: DiscoveredBrowser[] = [];
let selectedId: string | null = null;

function sendMessage(message: string, args: unknown[] = []) {
  // eslint-disable-next-line no-restricted-properties
  chrome.send(message, args);
}

function setMode(mode: 'import' | 'export') {
  const isImp = mode === 'import';
  tabImportBtn.classList.toggle('active', isImp);
  tabExportBtn.classList.toggle('active', !isImp);
  tabImportBtn.setAttribute('aria-selected', String(isImp));
  tabExportBtn.setAttribute('aria-selected', String(!isImp));
  panelImportEl.classList.toggle('hidden', !isImp);
  panelExportEl.classList.toggle('hidden', isImp);
  heroSubEl.textContent = isImp ?
      '从你常用的浏览器一键迁入登录态（Cookies）、书签与历史记录，打开常用网站即可保持已登录状态。' :
      '将当前 Browseokay 个人资料的书签、设置或站点 Cookies 导出到本地目录备份或迁移。';
}

function updateCheckAvailability() {
  const selected = browsers.find((b) => b.id === selectedId) || null;
  if (!selected) {
    importBtn.disabled = true;
    return;
  }
  chkCookies.disabled = !selected.hasCookies;
  if (!selected.hasCookies) {
    chkCookies.checked = false;
  } else {
    chkCookies.checked = true;
  }
  chkBookmarks.disabled = !selected.hasBookmarks;
  if (!selected.hasBookmarks) {
    chkBookmarks.checked = false;
  }
  chkHistory.disabled = !selected.hasHistory;
  if (!selected.hasHistory) {
    chkHistory.checked = false;
  }
  importBtn.disabled =
      !(chkCookies.checked || chkBookmarks.checked || chkHistory.checked);
}

function renderBrowserList() {
  browserListEl.textContent = '';
  if (browsers.length === 0) {
    const empty = document.createElement('div');
    empty.className = 'empty-row';
    empty.textContent = '未检测到其他浏览器的可迁移个人资料。';
    browserListEl.appendChild(empty);
    importBtn.disabled = true;
    return;
  }

  if (!selectedId || !browsers.some((b) => b.id === selectedId)) {
    selectedId = browsers[0]!.id;
  }

  for (const item of browsers) {
    const row = document.createElement('label');
    row.className =
        'browser-item' + (item.id === selectedId ? ' selected' : '');

    const radio = document.createElement('input');
    radio.type = 'radio';
    radio.name = 'sourceBrowser';
    radio.value = item.id;
    radio.checked = item.id === selectedId;
    radio.addEventListener('change', () => {
      selectedId = item.id;
      renderBrowserList();
      updateCheckAvailability();
    });

    const meta = document.createElement('div');
    meta.className = 'browser-meta';

    const title = document.createElement('div');
    title.className = 'browser-title';
    title.textContent = `${item.browserName} (${item.profileName})`;

    const sub = document.createElement('div');
    sub.className = 'browser-sub';
    sub.textContent = item.profileDir;

    meta.appendChild(title);
    meta.appendChild(sub);

    const badges = document.createElement('div');
    badges.className = 'badges';
    if (item.hasCookies) {
      const b = document.createElement('span');
      b.className = 'badge';
      b.textContent = '登录态';
      badges.appendChild(b);
    }
    if (item.hasBookmarks) {
      const b = document.createElement('span');
      b.className = 'badge';
      b.textContent = '书签';
      badges.appendChild(b);
    }
    if (item.hasHistory) {
      const b = document.createElement('span');
      b.className = 'badge';
      b.textContent = '历史';
      badges.appendChild(b);
    }

    row.appendChild(radio);
    row.appendChild(meta);
    row.appendChild(badges);
    browserListEl.appendChild(row);
  }

  updateCheckAvailability();
}

function showBanner(
    el: HTMLElement, kind: 'ok' | 'warn' | 'err', text: string) {
  el.className = `result-banner ${kind}`;
  el.textContent = text;
}

let importCompletedOnboarding = false;

window.onBrowsersDiscovered = (list: DiscoveredBrowser[]) => {
  browsers = Array.isArray(list) ? list : [];
  renderBrowserList();
};

window.onImportBrowserDataResult = (res: ImportResult) => {
  importBtn.disabled = false;
  importBtn.textContent = isOnboarding ? '开始使用 Browseokay' : '再次导入';

  if (res.keychainDenied) {
    showBanner(
        importResultEl, 'warn',
        `钥匙串访问被拒绝，未能解密登录态 Cookies；已为你导入 ${res.bookmarksImported} 条书签、` +
            `${res.historyImported} 条历史记录。如需要导入登录态，请再次点击「一键导入」并在 macOS 弹窗中选择「允许」。`);
  } else if (!res.ok) {
    showBanner(
        importResultEl, 'err',
        `导入遇到问题：${res.error || '未知错误'}`);
  } else {
    showBanner(
        importResultEl, 'ok',
        `导入完成！已导入 ${res.cookiesImported} 个登录态 Cookie、` +
            `${res.bookmarksImported} 条书签、${res.historyImported} 条历史记录。`);
    if (isOnboarding) {
      importCompletedOnboarding = true;
    }
  }
};

window.onExportBrowserDataResult = (res: ExportResult) => {
  exportBtn.disabled = false;
  exportBtn.textContent = '选择导出目录…';
  if (res.cancelled) {
    return;
  }
  if (!res.ok) {
    showBanner(exportResultEl, 'err', `导出失败：${res.error || '未知错误'}`);
    return;
  }
  const parts: string[] = [];
  if (res.bookmarksExported >= 0 && expBookmarks.checked) {
    parts.push(`${res.bookmarksExported} 条书签 (bookmarks.html)`);
  }
  if (res.settingsExported) {
    parts.push('Browseokay 设置 (browseokay-settings.json)');
  }
  if (expCookies.checked) {
    parts.push(`${res.cookiesExported} 个 Cookie (cookies.json)`);
  }
  showBanner(
      exportResultEl, 'ok',
      `导出成功到 ${res.outputDir}：${parts.join('、')}`);
};

if (isOnboarding) {
  heroBadgeEl.textContent = '首次使用引导';
  heroTitleEl.textContent = '欢迎来到 Browseokay';
  modeTabsEl.classList.add('hidden');
  importBtn.textContent = '一键导入并开始';
} else {
  heroBadgeEl.textContent = '个人资料数据';
  heroTitleEl.textContent = '迁移与导出数据';
  skipBtn.classList.add('hidden');
  if (window.location.hash === '#export') {
    setMode('export');
  }
}

tabImportBtn.addEventListener('click', () => setMode('import'));
tabExportBtn.addEventListener('click', () => setMode('export'));

refreshBtn.addEventListener('click', () => {
  browserListEl.textContent = '';
  const row = document.createElement('div');
  row.className = 'loading-row';
  row.textContent = '正在重新扫描…';
  browserListEl.appendChild(row);
  sendMessage('discoverBrowsers', []);
});

for (const chk of [chkCookies, chkBookmarks, chkHistory]) {
  chk.addEventListener('change', () => {
    importBtn.disabled =
        !(chkCookies.checked || chkBookmarks.checked || chkHistory.checked) ||
        !selectedId;
  });
}

skipBtn.addEventListener('click', () => {
  sendMessage('finishOnboarding', []);
});

importBtn.addEventListener('click', () => {
  if (importCompletedOnboarding) {
    sendMessage('finishOnboarding', []);
    return;
  }
  const selected = browsers.find((b) => b.id === selectedId);
  if (!selected) {
    return;
  }
  importBtn.disabled = true;
  importBtn.textContent = '正在导入…';
  importResultEl.className = 'result-banner hidden';
  sendMessage('importBrowserData', [{
    browserName: selected.browserName,
    profileDir: selected.profileDir,
    kind: selected.kind,
    keychainService: selected.keychainService,
    keychainAccount: selected.keychainAccount,
    importCookies: chkCookies.checked,
    importBookmarks: chkBookmarks.checked,
    importHistory: chkHistory.checked,
  }]);
});

exportBtn.addEventListener('click', () => {
  exportBtn.disabled = true;
  exportBtn.textContent = '正在导出…';
  exportResultEl.className = 'result-banner hidden';
  sendMessage('exportBrowserData', [{
    includeBookmarks: expBookmarks.checked,
    includeSettings: expSettings.checked,
    includeCookies: expCookies.checked,
  }]);
});

sendMessage('discoverBrowsers', []);
