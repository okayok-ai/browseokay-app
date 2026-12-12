// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_icon/cr_icon.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AutoBackupUnit, BrowseokayAccountStatus, BrowseokayNtpConfig, BrowseokayNtpState, BrowseokaySnapshotSummary} from './browseokay_ntp_shared.js';
import {buildSyncPayload, createBrowseokaySnapshot, DEFAULT_BO_CONFIG, DEFAULT_BO_SITES, getBrowseokayAccountStatus, listBrowseokaySnapshots, mergeBoConfig, pushBrowseokayCloudState, restoreBrowseokaySnapshot, saveBrowseokayNtpState, startBrowseokaySignIn, toWebUiImageUrl} from './browseokay_ntp_shared.js';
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
      avatarFailed_: {type: Boolean},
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
  private accessor manualSnapshots_: BrowseokaySnapshotSummary[] = [];
  private accessor autoSnapshots_: BrowseokaySnapshotSummary[] = [];
  protected accessor loadingSnapshots_: boolean = false;
  protected accessor busy_: boolean = false;
  protected accessor statusMessage_: string = '';
  private accessor avatarFailed_: boolean = false;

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
      this.avatarFailed_ = false;
      const acct = await getBrowseokayAccountStatus();
      this.account_ = acct || {signedIn: false};
    } catch {
      this.account_ = {signedIn: false};
    }
  }

  protected getAccountAvatarSrc_(): string {
    if (this.avatarFailed_) {
      return '';
    }
    if (this.account_.avatarData) {
      return this.account_.avatarData;
    }
    return toWebUiImageUrl(this.account_.avatarUrl);
  }

  protected getAccountInitial_(): string {
    const label = (this.account_.name || this.account_.email || 'B').trim();
    return label.slice(0, 1).toUpperCase();
  }

  protected onAvatarError_() {
    this.avatarFailed_ = true;
  }

  protected getAutoBackupMaxValue_(): number {
    const unit = this.config.autoBackupUnit || 'day';
    return unit === 'hour' ? 24 : (unit === 'week' ? 12 : 30);
  }

  protected getAutoBackupUnitLabel_(): string {
    const unit = this.config.autoBackupUnit || 'day';
    return unit === 'hour' ? '小时' : (unit === 'week' ? '周' : '天');
  }

  protected onAutoBackupToggleClick_() {
    const next: BrowseokayNtpConfig = {
      ...this.config,
      autoBackupEnabled: !this.config.autoBackupEnabled,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onAutoBackupStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']) || 0;
    const maxVal = this.getAutoBackupMaxValue_();
    const nextVal =
        Math.min(maxVal, Math.max(1, (this.config.autoBackupValue || 1) + delta));
    if (nextVal === this.config.autoBackupValue) {
      return;
    }
    const next: BrowseokayNtpConfig = {
      ...this.config,
      autoBackupValue: nextVal,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onAutoBackupValueChange_(e: Event) {
    const raw = Number((e.target as HTMLInputElement).value);
    if (!Number.isFinite(raw) || raw < 1) {
      return;
    }
    const maxVal = this.getAutoBackupMaxValue_();
    const nextVal = Math.min(maxVal, Math.max(1, Math.round(raw)));
    const next: BrowseokayNtpConfig = {
      ...this.config,
      autoBackupValue: nextVal,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onAutoBackupUnitClick_(e: Event) {
    const unit = (e.currentTarget as HTMLElement).dataset['unit'] as
        AutoBackupUnit;
    if (!unit || unit === this.config.autoBackupUnit) {
      return;
    }
    const maxVal = unit === 'hour' ? 24 : (unit === 'week' ? 12 : 30);
    const nextVal = Math.min(maxVal, Math.max(1, this.config.autoBackupValue || 1));
    const next: BrowseokayNtpConfig = {
      ...this.config,
      autoBackupUnit: unit,
      autoBackupValue: nextVal,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected getTimelineSnapshots_(): BrowseokaySnapshotSummary[] {
    const combined: BrowseokaySnapshotSummary[] = [
      ...this.manualSnapshots_.map(item => ({...item, kind: 'manual' as const})),
      ...this.autoSnapshots_.map(item => ({...item, kind: 'auto' as const})),
    ];
    combined.sort((a, b) => {
      const ta = new Date(a.created_at).getTime() || 0;
      const tb = new Date(b.created_at).getTime() || 0;
      return tb - ta;
    });
    return combined;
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

  protected onCloudSyncToggleClick_() {
    const next: BrowseokayNtpConfig = {
      ...this.config,
      cloudSyncEnabled: !this.config.cloudSyncEnabled,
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
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-sync-page': BrowseokaySyncPageElement;
  }
}

customElements.define(BrowseokaySyncPageElement.is, BrowseokaySyncPageElement);
