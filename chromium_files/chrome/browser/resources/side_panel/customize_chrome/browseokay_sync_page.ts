// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_icon/cr_icon.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayAccountStatus, BrowseokayNtpConfig, BrowseokayNtpState, BrowseokaySnapshotSummary, BrowseokaySyncPayload} from './browseokay_ntp_shared.js';
import {buildSyncPayload, createBrowseokaySnapshot, DEFAULT_BO_CONFIG, DEFAULT_BO_SITES, getBrowseokayAccountStatus, listBrowseokaySnapshots, mergeBoConfig, pushBrowseokayCloudState, repairBrowseokayState, restoreBrowseokaySnapshot, saveBrowseokayNtpState, startBrowseokaySignIn} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_sync_page.html.js';

type SyncViewMode = 'main' | 'snapshots';

export class BrowseokaySyncPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-sync-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      boState: {type: Object},
      config: {type: Object},
      viewMode_: {type: String},
      account_: {type: Object},
      manualSnapshots_: {type: Array},
      autoSnapshots_: {type: Array},
      loadingSnapshots_: {type: Boolean},
      busy_: {type: Boolean},
      statusMessage_: {type: String},
    };
  }

  accessor boState: BrowseokayNtpState = {
    wallpaper: null,
    dim: 18,
    blur: 0,
    minimalMode: false,
    showClock: true,
    dailyWallpaper: false,
    dailyLastDate: '',
  };
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;

  protected accessor viewMode_: SyncViewMode = 'main';
  protected accessor account_: BrowseokayAccountStatus = {signedIn: false};
  protected accessor manualSnapshots_: BrowseokaySnapshotSummary[] = [];
  protected accessor autoSnapshots_: BrowseokaySnapshotSummary[] = [];
  protected accessor loadingSnapshots_: boolean = false;
  protected accessor busy_: boolean = false;
  protected accessor statusMessage_: string = '';

  override connectedCallback() {
    super.connectedCallback();
    void this.refreshAccount_();
  }

  resetSubView() {
    this.viewMode_ = 'main';
    this.statusMessage_ = '';
  }

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected onHeadingBackButtonClick_() {
    if (this.viewMode_ === 'snapshots') {
      this.viewMode_ = 'main';
      this.statusMessage_ = '';
      return;
    }
    this.fire('back-click');
  }

  protected formatSyncTime_(isoOrEmpty?: string): string {
    if (!isoOrEmpty) {
      return '尚未同步';
    }
    const d = new Date(isoOrEmpty);
    if (Number.isNaN(d.getTime())) {
      return '尚未同步';
    }
    const y = d.getFullYear();
    const m = d.getMonth() + 1;
    const day = d.getDate();
    const hh = String(d.getHours()).padStart(2, '0');
    const mm = String(d.getMinutes()).padStart(2, '0');
    return `${y}年${m}月${day}日 ${hh}:${mm}`;
  }

  protected formatNodeTime_(iso: string): string {
    const d = new Date(iso);
    if (Number.isNaN(d.getTime())) {
      return iso;
    }
    const y = d.getFullYear();
    const m = String(d.getMonth() + 1).padStart(2, '0');
    const day = String(d.getDate()).padStart(2, '0');
    const hh = String(d.getHours()).padStart(2, '0');
    const mm = String(d.getMinutes()).padStart(2, '0');
    return `${y}年${m}月${day}日 ${hh}:${mm}`;
  }

  private async refreshAccount_() {
    try {
      const acct = await getBrowseokayAccountStatus();
      this.account_ = acct || {signedIn: false};
    } catch {
      this.account_ = {signedIn: false};
    }
  }

  private async loadSnapshots_() {
    this.loadingSnapshots_ = true;
    try {
      const res = await listBrowseokaySnapshots();
      if (res.ok && res.data) {
        this.manualSnapshots_ = res.data.manual || [];
        this.autoSnapshots_ = res.data.auto || [];
      } else if (res.error) {
        this.statusMessage_ = res.error;
      }
    } finally {
      this.loadingSnapshots_ = false;
    }
  }

  protected onSignInClick_() {
    void startBrowseokaySignIn();
  }

  protected onCloudSyncToggleChange_(e: Event) {
    const checked = (e.target as CrToggleElement).checked;
    const next: BrowseokayNtpConfig = {
      ...this.config,
      cloudSyncEnabled: checked,
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onManageSnapshotsClick_() {
    this.viewMode_ = 'snapshots';
    this.statusMessage_ = '';
    void this.loadSnapshots_();
  }

  protected async onBackupNowClick_() {
    if (this.busy_) {
      return;
    }
    this.busy_ = true;
    this.statusMessage_ = '';
    try {
      const payload = buildSyncPayload(this.boState);
      const pushRes = await pushBrowseokayCloudState(
          payload, this.config.lastSyncVersion || 0, true, false);
      const snapRes = await createBrowseokaySnapshot('manual', '手动备份', payload);
      if (pushRes.ok && pushRes.data && snapRes.ok) {
        const nextConfig: BrowseokayNtpConfig = {
          ...this.config,
          lastSyncVersion: pushRes.data.version,
          lastSyncAt: pushRes.data.updated_at,
        };
        this.config = nextConfig;
        await saveBrowseokayNtpState({config: nextConfig});
        this.statusMessage_ = '已备份并创建历史恢复节点';
        if (this.viewMode_ === 'snapshots') {
          await this.loadSnapshots_();
        }
      } else {
        this.statusMessage_ = snapRes.error || pushRes.error || '备份失败';
      }
    } finally {
      this.busy_ = false;
    }
  }

  protected async onRestoreSnapshotClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'];
    if (!id || this.busy_) {
      return;
    }
    this.busy_ = true;
    this.statusMessage_ = '';
    try {
      const res = await restoreBrowseokaySnapshot(id);
      if (res.ok && res.data?.payload) {
        const p = res.data.payload;
        const nextConfig = mergeBoConfig({
          ...p.config,
          cloudSyncEnabled: this.config.cloudSyncEnabled,
          lastSyncVersion: res.data.version,
          lastSyncAt: res.data.updated_at,
          localModifiedAt: Date.now(),
        });
        await saveBrowseokayNtpState({
          wallpaper: p.wallpaper ?? null,
          dim: typeof p.dim === 'number' ? p.dim : 18,
          blur: typeof p.blur === 'number' ? p.blur : 0,
          minimalMode: p.minimalMode,
          showClock: nextConfig.headerMode === 'clock',
          dailyWallpaper: p.dailyWallpaper,
          dailyLastDate: p.dailyLastDate || '',
          config: nextConfig,
          sites: Array.isArray(p.sites) && p.sites.length > 0
              ? p.sites
              : DEFAULT_BO_SITES,
        });
        this.statusMessage_ = '已成功从该备份节点恢复';
        await this.loadSnapshots_();
      } else {
        this.statusMessage_ = res.error || '恢复备份节点失败';
      }
    } finally {
      this.busy_ = false;
    }
  }

  protected onExportBackupClick_() {
    const payload: BrowseokaySyncPayload & {exportedAt: string, format: string} =
        {
          format: 'browseokay-ntp-backup-v1',
          exportedAt: new Date().toISOString(),
          ...buildSyncPayload(this.boState),
        };
    const blob = new Blob(
        [JSON.stringify(payload, null, 2)], {type: 'application/json'});
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    const today = new Date().toISOString().slice(0, 10).replace(/-/g, '');
    a.href = url;
    a.download = `browseokay-ntp-backup-${today}.json`;
    a.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
    this.statusMessage_ = '已导出备份文件';
  }

  protected onImportBackupClick_() {
    this.shadowRoot.querySelector<HTMLInputElement>('#backupFileInput')?.click();
  }

  protected onBackupFileChange_(e: Event) {
    const input = e.target as HTMLInputElement;
    const file = input.files?.[0];
    input.value = '';
    if (!file) {
      return;
    }
    const reader = new FileReader();
    reader.onload = async () => {
      try {
        const parsed = JSON.parse(String(reader.result || '{}')) as
            Partial<BrowseokaySyncPayload>;
        if (!parsed || typeof parsed !== 'object' ||
            (!parsed.config && !parsed.sites)) {
          this.statusMessage_ = '备份文件格式无效';
          return;
        }
        const nextConfig = mergeBoConfig({
          ...(parsed.config || {}),
          cloudSyncEnabled: this.config.cloudSyncEnabled,
          localModifiedAt: Date.now(),
        });
        await saveBrowseokayNtpState({
          wallpaper: parsed.wallpaper ?? null,
          dim: typeof parsed.dim === 'number' ? parsed.dim : 18,
          blur: typeof parsed.blur === 'number' ? parsed.blur : 0,
          minimalMode: Boolean(parsed.minimalMode),
          showClock: nextConfig.headerMode === 'clock',
          dailyWallpaper: Boolean(parsed.dailyWallpaper),
          dailyLastDate: parsed.dailyLastDate || '',
          config: nextConfig,
          sites: Array.isArray(parsed.sites) && parsed.sites.length > 0
              ? parsed.sites
              : DEFAULT_BO_SITES,
        });
        this.statusMessage_ = '已从备份文件恢复桌面数据';
      } catch {
        this.statusMessage_ = '无法解析备份 JSON 文件';
      }
    };
    reader.readAsText(file);
  }

  protected async onRepairDataClick_() {
    const result = repairBrowseokayState(this.boState);
    await saveBrowseokayNtpState(result.patch);
    this.statusMessage_ = result.removedDuplicates > 0
        ? `已整理 ${result.repairedSitesCount} 个网站并清理 ${result.removedDuplicates} 项重复或异常数据`
        : `数据校验完成，${result.repairedSitesCount} 个网站状态正常`;
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-sync-page': BrowseokaySyncPageElement;
  }
}

customElements.define(BrowseokaySyncPageElement.is, BrowseokaySyncPageElement);
