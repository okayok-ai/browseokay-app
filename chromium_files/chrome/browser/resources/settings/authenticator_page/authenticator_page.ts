// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '../settings_page/settings_section.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {sendWithPromise} from 'chrome://resources/js/cr.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getSearchManager} from '../search_settings.js';
import type {SettingsPlugin} from '../settings_main/settings_plugin.js';

import {getCss} from './authenticator_page.css.js';
import {getHtml} from './authenticator_page.html.js';

interface BrowseokayTotpEntry {
  id: string;
  issuer: string;
  account: string;
  domains: string[];
  code: string;
  remainingSeconds: number;
  period: number;
  digits: number;
  algorithm: string;
  dirty: boolean;
}

interface BrowseokayTotpDeletedEntry {
  id: string;
  issuer: string;
  account: string;
  domains: string[];
  daysRemaining: number;
  deletedAtMs: number;
}

interface BrowseokayVaultStatus {
  signedIn: boolean;
  cloudSyncEnabled: boolean;
  allowAgentAutofill: boolean;
  allowAgentReadCode: boolean;
  unlocked: boolean;
  hasRemoteKeyring: boolean;
  syncInProgress: boolean;
  keyVersion: number;
  lastSyncVersion: number;
  syncError: string;
}

interface BrowseokayTotpState {
  entries: BrowseokayTotpEntry[];
  deletedEntries?: BrowseokayTotpDeletedEntry[];
  vault: BrowseokayVaultStatus;
  requireTouchId: boolean;
  selfTestPassed: boolean;
}

type AgentPermissionMode = 'autofill'|'full'|'deny';

const AGENT_PERM_META: Record<AgentPermissionMode, {
  badgeText: string,
  badgeClass: string,
  sublabel: string,
  allowAutofill: boolean,
  allowReadCode: boolean,
  bannerText: string,
}> = {
  autofill: {
    badgeText: '推荐',
    badgeClass: 'is-ready',
    sublabel: '严格校验当前网页域名并直接填码，Agent 无法读取验证码',
    allowAutofill: true,
    allowReadCode: false,
    bannerText: '已设为「仅自动填入（推荐）」，Agent 无法读取验证码',
  },
  full: {
    badgeText: '谨慎',
    badgeClass: 'is-partial',
    sublabel: '允许自动填入，并允许 Agent 读取当前域名的实时 6 位动态码（不会泄露账号密钥）',
    allowAutofill: true,
    allowReadCode: true,
    bannerText: '已设为「完全访问」，Agent 可在匹配域名页面读取实时动态码',
  },
  deny: {
    badgeText: '已禁止',
    badgeClass: 'is-missing',
    sublabel: '不允许 AI Agent 自动填入或读取任何 2FA 验证码',
    allowAutofill: false,
    allowReadCode: false,
    bannerText: '已禁止 AI Agent 访问 2FA 验证码',
  },
};

const SettingsAuthenticatorPageElementBase = WebUiListenerMixinLit(CrLitElement);

export class SettingsAuthenticatorPageElement extends
    SettingsAuthenticatorPageElementBase implements SettingsPlugin {
  static get is() {
    return 'settings-authenticator-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      totpState_: {type: Object},
      showTotpAddPanel_: {type: Boolean},
      totpUriInput_: {type: String},
      totpIssuerInput_: {type: String},
      totpAccountInput_: {type: String},
      totpSecretInput_: {type: String},
      totpDomainInput_: {type: String},
      totpStatusBanner_: {type: String},
      totpStatusKind_: {type: String},
      totpBusy_: {type: Boolean},
      exportedUris_: {type: String},
      copiedEntryId_: {type: String},
      pendingDeleteEntry_: {type: Object},
      pendingPurgeEntry_: {type: Object},
      showPurgeAllDialog_: {type: Boolean},
    };
  }

  protected accessor totpState_: BrowseokayTotpState|null = null;
  protected accessor showTotpAddPanel_: boolean = false;
  protected accessor totpUriInput_: string = '';
  protected accessor totpIssuerInput_: string = '';
  protected accessor totpAccountInput_: string = '';
  protected accessor totpSecretInput_: string = '';
  protected accessor totpDomainInput_: string = '';
  protected accessor totpStatusBanner_: string = '';
  protected accessor totpStatusKind_: 'info'|'success'|'error' = 'info';
  protected accessor totpBusy_: boolean = false;
  protected accessor exportedUris_: string = '';
  protected accessor copiedEntryId_: string = '';
  protected accessor pendingDeleteEntry_: BrowseokayTotpEntry|null = null;
  protected accessor pendingPurgeEntry_: BrowseokayTotpDeletedEntry|null = null;
  protected accessor showPurgeAllDialog_: boolean = false;
  private totpTickTimer_: number|null = null;
  private statusTimer_: number|null = null;
  private copyTimer_: number|null = null;

  override connectedCallback() {
    super.connectedCallback();
    this.addWebUiListener(
        'browseokay-totp-updated',
        (state: BrowseokayTotpState) => {
          this.totpState_ = state;
        });
    this.refreshBrowseokayTotpState_();
    this.totpTickTimer_ = window.setInterval(() => {
      if (this.totpState_ && this.totpState_.entries.length > 0) {
        this.refreshBrowseokayTotpState_();
      }
    }, 1000);
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    if (this.totpTickTimer_ !== null) {
      window.clearInterval(this.totpTickTimer_);
      this.totpTickTimer_ = null;
    }
    if (this.statusTimer_ !== null) {
      window.clearTimeout(this.statusTimer_);
      this.statusTimer_ = null;
    }
    if (this.copyTimer_ !== null) {
      window.clearTimeout(this.copyTimer_);
      this.copyTimer_ = null;
    }
  }

  // SettingsPlugin implementation
  async searchContents(query: string) {
    const searchRequest = await getSearchManager().search(query, this);
    return searchRequest.getSearchResult();
  }

  private setStatusBanner_(
      message: string, kind: 'info'|'success'|'error' = 'info',
      autoDismissMs: number = 0) {
    if (this.statusTimer_ !== null) {
      window.clearTimeout(this.statusTimer_);
      this.statusTimer_ = null;
    }
    this.totpStatusBanner_ = message;
    this.totpStatusKind_ = kind;
    if (autoDismissMs > 0 && message) {
      this.statusTimer_ = window.setTimeout(() => {
        this.totpStatusBanner_ = '';
        this.statusTimer_ = null;
      }, autoDismissMs);
    }
  }

  private async refreshBrowseokayTotpState_() {
    try {
      const state = await sendWithPromise<BrowseokayTotpState>(
          'getBrowseokayTotpState');
      this.totpState_ = state;
    } catch (_) {
      // Handler unavailable in standalone tests.
    }
  }

  protected hasEntries_(): boolean {
    return (this.totpState_?.entries?.length ?? 0) > 0;
  }

  protected showEmptyState_(): boolean {
    return !this.hasEntries_() && !this.showTotpAddPanel_;
  }

  protected getHeaderBadgeText_(): string {
    if (this.totpState_ && !this.totpState_.selfTestPassed) {
      return '加密自检异常';
    }
    const count = this.totpState_?.entries?.length ?? 0;
    if (count > 0) {
      return `${count} 个账号`;
    }
    return '本地加密存储';
  }

  protected getHeaderBadgeClass_(): string {
    if (this.totpState_ && !this.totpState_.selfTestPassed) {
      return 'is-error';
    }
    return 'is-ready';
  }

  protected isTouchIdEnabled_(): boolean {
    return this.totpState_?.requireTouchId ?? true;
  }

  protected getAgentPermissionMode_(): AgentPermissionMode {
    const v = this.totpState_?.vault;
    if (!v) {
      return 'autofill';
    }
    if (!v.allowAgentAutofill && !v.allowAgentReadCode) {
      return 'deny';
    }
    if (v.allowAgentReadCode) {
      return 'full';
    }
    return 'autofill';
  }

  protected getAgentPermissionBadgeText_(): string {
    return AGENT_PERM_META[this.getAgentPermissionMode_()].badgeText;
  }

  protected getAgentPermissionBadgeClass_(): string {
    return AGENT_PERM_META[this.getAgentPermissionMode_()].badgeClass;
  }

  protected getAgentPermissionSublabel_(): string {
    return AGENT_PERM_META[this.getAgentPermissionMode_()].sublabel;
  }

  protected isCloudSyncEnabled_(): boolean {
    return this.totpState_?.vault?.cloudSyncEnabled ?? true;
  }

  protected isCloudSyncToggleDisabled_(): boolean {
    return !this.totpState_?.vault?.signedIn || this.totpBusy_;
  }

  protected isSyncNowVisible_(): boolean {
    const v = this.totpState_?.vault;
    return Boolean(v?.signedIn && v?.cloudSyncEnabled);
  }

  protected getVaultBadgeText_(): string {
    const v = this.totpState_?.vault;
    if (!v?.signedIn) {
      return '未登录';
    }
    if (!v.cloudSyncEnabled) {
      return '已关闭';
    }
    if (v.syncError) {
      return '同步异常';
    }
    if (v.syncInProgress) {
      return '同步中';
    }
    if (v.unlocked) {
      return '已同步';
    }
    return '准备中';
  }

  protected getVaultBadgeClass_(): string {
    const v = this.totpState_?.vault;
    if (!v?.signedIn || !v.cloudSyncEnabled) {
      return 'is-missing';
    }
    if (v.syncError) {
      return 'is-error';
    }
    if (v.syncInProgress || !v.unlocked) {
      return 'is-partial';
    }
    return 'is-ready';
  }

  protected getVaultSublabel_(): string {
    const v = this.totpState_?.vault;
    if (!v?.signedIn) {
      return '登录 Browseokay 账号后自动跨设备加密同步（macOS / Windows / Linux）';
    }
    if (!v.cloudSyncEnabled) {
      return '已关闭云端同步，仅在当前设备使用系统钥匙串加密保存';
    }
    if (v.syncError) {
      return `同步失败：${v.syncError}`;
    }
    if (v.unlocked) {
      return '跨设备自动加密同步（macOS / Windows / Linux）';
    }
    return '正在准备跨设备加密同步...';
  }

  protected getStatusBannerClass_(): string {
    if (this.totpStatusKind_ === 'success') {
      return 'is-success';
    }
    if (this.totpStatusKind_ === 'error') {
      return 'is-error';
    }
    return '';
  }

  protected getCountdownPercent_(entry: BrowseokayTotpEntry): number {
    const period = entry.period > 0 ? entry.period : 30;
    const pct = Math.round((entry.remainingSeconds / period) * 100);
    return Math.max(0, Math.min(100, pct));
  }

  protected isCountdownLow_(entry: BrowseokayTotpEntry): boolean {
    return entry.remainingSeconds <= 5;
  }

  protected getEntryTitle_(entry: BrowseokayTotpEntry): string {
    return (entry.issuer || entry.account || '未知服务').trim();
  }

  protected getEntryInitial_(entry: BrowseokayTotpEntry): string {
    const title = this.getEntryTitle_(entry);
    const ch = Array.from(title).find(c => /[A-Za-z0-9\u4e00-\u9fa5]/.test(c));
    return ch ? ch.toUpperCase() : '2';
  }

  protected getEntrySubtitle_(entry: BrowseokayTotpEntry): string {
    const title = this.getEntryTitle_(entry);
    const parts: string[] = [];
    const acc = (entry.account || '').trim();
    if (acc && acc !== title) {
      parts.push(acc);
    }
    if (entry.domains && entry.domains.length > 0) {
      parts.push(entry.domains.join(', '));
    }
    const algo = (entry.algorithm || 'SHA1').toUpperCase();
    if (entry.digits !== 6 || algo !== 'SHA1') {
      parts.push(`${algo} / ${entry.digits} 位`);
    }
    return parts.join(' · ') || '未绑定域名';
  }

  protected getRingDashOffset_(entry: BrowseokayTotpEntry): string {
    const circumference = 2 * Math.PI * 7.5;
    const period = entry.period > 0 ? entry.period : 30;
    const ratio = Math.max(0, Math.min(1, entry.remainingSeconds / period));
    return (circumference * (1 - ratio)).toFixed(2);
  }

  protected getDeletedEntries_(): BrowseokayTotpDeletedEntry[] {
    return this.totpState_?.deletedEntries ?? [];
  }

  protected getDeletedTitle_(entry: BrowseokayTotpDeletedEntry): string {
    return (entry.issuer || entry.account || '未知服务').trim();
  }

  protected getDeletedInitial_(entry: BrowseokayTotpDeletedEntry): string {
    const title = this.getDeletedTitle_(entry);
    const ch = Array.from(title).find(c => /[A-Za-z0-9\u4e00-\u9fa5]/.test(c));
    return ch ? ch.toUpperCase() : '2';
  }

  protected getDeletedSubtitle_(entry: BrowseokayTotpDeletedEntry): string {
    const title = this.getDeletedTitle_(entry);
    const parts: string[] = [];
    const acc = (entry.account || '').trim();
    if (acc && acc !== title) {
      parts.push(acc);
    }
    parts.push(`${entry.daysRemaining} 天后清除`);
    return parts.join(' · ');
  }

  protected formatTotpCode_(code: string): string {
    if (code.length === 6) {
      return `${code.slice(0, 3)} ${code.slice(3)}`;
    }
    if (code.length === 8) {
      return `${code.slice(0, 4)} ${code.slice(4)}`;
    }
    return code || '------';
  }

  protected onToggleTotpAddPanelClick_() {
    this.showTotpAddPanel_ = !this.showTotpAddPanel_;
  }

  protected onCancelTotpAddClick_() {
    this.showTotpAddPanel_ = false;
  }

  protected onTotpUriInput_(e: Event) {
    this.totpUriInput_ = (e.target as HTMLInputElement).value;
  }

  protected onTotpIssuerInput_(e: Event) {
    this.totpIssuerInput_ = (e.target as HTMLInputElement).value;
  }

  protected onTotpAccountInput_(e: Event) {
    this.totpAccountInput_ = (e.target as HTMLInputElement).value;
  }

  protected onTotpSecretInput_(e: Event) {
    this.totpSecretInput_ = (e.target as HTMLInputElement).value;
  }

  protected onTotpDomainInput_(e: Event) {
    this.totpDomainInput_ = (e.target as HTMLInputElement).value;
  }

  protected async onAddTotpSubmitClick_() {
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{
        ok: boolean,
        addedCount: number,
        message: string,
      }>('addBrowseokayTotp', {
        uri: this.totpUriInput_.trim(),
        issuer: this.totpIssuerInput_.trim(),
        account: this.totpAccountInput_.trim(),
        secret: this.totpSecretInput_.trim(),
        domain: this.totpDomainInput_.trim(),
      });
      this.setStatusBanner_(
          res.message || (res.ok ? '已添加 2FA 账号' : '添加失败'),
          res.ok ? 'success' : 'error', res.ok ? 2500 : 0);
      if (res.ok) {
        this.totpUriInput_ = '';
        this.totpIssuerInput_ = '';
        this.totpAccountInput_ = '';
        this.totpSecretInput_ = '';
        this.totpDomainInput_ = '';
        this.showTotpAddPanel_ = false;
        await this.refreshBrowseokayTotpState_();
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onCopyTotpCodeClick_(e: Event) {
    const el = e.currentTarget as HTMLElement;
    const code = el.dataset['code'] || '';
    const entryId = el.dataset['id'] || '';
    if (!code) {
      return;
    }
    try {
      await navigator.clipboard.writeText(code);
      this.copiedEntryId_ = entryId;
      if (this.copyTimer_ !== null) {
        window.clearTimeout(this.copyTimer_);
      }
      this.copyTimer_ = window.setTimeout(() => {
        this.copiedEntryId_ = '';
        this.copyTimer_ = null;
      }, 1500);
    } catch (_) {
      this.setStatusBanner_('复制失败，请手动复制', 'error');
    }
  }

  protected getDeleteTargetLabel_(): string {
    const entry = this.pendingDeleteEntry_;
    if (!entry) {
      return '';
    }
    const issuer = (entry.issuer || '').trim();
    const account = (entry.account || '').trim();
    if (issuer && account && issuer !== account) {
      return `${issuer} · ${account}`;
    }
    return issuer || account || '该 2FA 账号';
  }

  protected onDeleteTotpClick_(e: Event) {
    const btn = e.currentTarget as HTMLElement;
    const id = btn.dataset['id'] || '';
    const entry =
        (this.totpState_?.entries ?? []).find(item => item.id === id) ?? null;
    if (!entry) {
      return;
    }
    this.pendingDeleteEntry_ = entry;
  }

  protected getPurgeTargetLabel_(): string {
    const entry = this.pendingPurgeEntry_;
    if (!entry) {
      return '';
    }
    const issuer = (entry.issuer || '').trim();
    const account = (entry.account || '').trim();
    if (issuer && account && issuer !== account) {
      return `${issuer} · ${account}`;
    }
    return issuer || account || '该 2FA 账号';
  }

  protected async onRestoreTotpClick_(e: Event) {
    const btn = e.currentTarget as HTMLElement;
    const id = btn.dataset['id'] || '';
    if (!id || this.totpBusy_) {
      return;
    }
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean}>(
          'restoreBrowseokayTotp', id);
      if (res?.ok) {
        await this.refreshBrowseokayTotpState_();
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected onPurgeAllClick_() {
    if (this.totpBusy_ || this.getDeletedEntries_().length === 0) {
      return;
    }
    this.showPurgeAllDialog_ = true;
  }

  protected onPurgeAllDialogClose_() {
    this.cancelPurgeAll_();
  }

  protected onCancelPurgeAllClick_() {
    this.cancelPurgeAll_();
  }

  private cancelPurgeAll_() {
    if (this.totpBusy_) {
      return;
    }
    this.showPurgeAllDialog_ = false;
  }

  protected async onConfirmPurgeAllClick_() {
    if (this.totpBusy_) {
      return;
    }
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean, error?: string}>(
          'purgeAllDeletedBrowseokayTotp');
      this.showPurgeAllDialog_ = false;
      if (res?.ok) {
        await this.refreshBrowseokayTotpState_();
      } else {
        this.setStatusBanner_(res?.error || '清空回收站失败', 'error', 3000);
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected onPurgeTotpClick_(e: Event) {
    const btn = e.currentTarget as HTMLElement;
    const id = btn.dataset['id'] || '';
    const entry = this.getDeletedEntries_().find(item => item.id === id) ?? null;
    if (!entry) {
      return;
    }
    this.pendingPurgeEntry_ = entry;
  }

  protected onPurgeConfirmDialogClose_() {
    this.cancelPendingPurge_();
  }

  protected onCancelPurgeClick_() {
    this.cancelPendingPurge_();
  }

  private cancelPendingPurge_() {
    if (this.totpBusy_) {
      return;
    }
    this.pendingPurgeEntry_ = null;
  }

  protected async onConfirmPurgeTotpClick_() {
    const target = this.pendingPurgeEntry_;
    if (!target || this.totpBusy_) {
      return;
    }
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean, error?: string}>(
          'purgeBrowseokayTotp', target.id);
      this.pendingPurgeEntry_ = null;
      if (res?.ok) {
        await this.refreshBrowseokayTotpState_();
      } else {
        this.setStatusBanner_(res?.error || '永久删除失败', 'error', 3000);
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected onDeleteConfirmDialogClose_() {
    this.cancelPendingDelete_();
  }

  protected onCancelDeleteClick_() {
    this.cancelPendingDelete_();
  }

  private cancelPendingDelete_() {
    if (this.totpBusy_) {
      return;
    }
    this.pendingDeleteEntry_ = null;
  }

  protected async onConfirmDeleteTotpClick_() {
    const target = this.pendingDeleteEntry_;
    if (!target || this.totpBusy_) {
      return;
    }
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean, error?: string}>(
          'deleteBrowseokayTotp', target.id);
      this.pendingDeleteEntry_ = null;
      if (res?.ok) {
        await this.refreshBrowseokayTotpState_();
      } else {
        this.setStatusBanner_(res?.error || '删除失败', 'error', 3000);
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onTouchIdToggleChange_(e: Event) {
    const checked = (e.currentTarget as CrToggleElement).checked;
    await sendWithPromise('setBrowseokayTotpTouchId', checked);
    if (this.totpState_) {
      this.totpState_ = {...this.totpState_, requireTouchId: checked};
    }
    this.setStatusBanner_(
        checked ? '已开启生物识别 / 系统密码保护' :
                  '已关闭填入与导出时的本机身份验证',
        'success', 2500);
  }

  protected async onAgentPermissionChange_(e: Event) {
    const raw = (e.currentTarget as HTMLSelectElement).value;
    const mode: AgentPermissionMode =
        raw === 'full' || raw === 'deny' ? raw : 'autofill';
    const meta = AGENT_PERM_META[mode];
    await Promise.all([
      sendWithPromise('setBrowseokayTotpAgentAutofill', meta.allowAutofill),
      sendWithPromise('setBrowseokayTotpAgentReadCode', meta.allowReadCode),
    ]);
    if (this.totpState_) {
      this.totpState_ = {
        ...this.totpState_,
        vault: {
          ...this.totpState_.vault,
          allowAgentAutofill: meta.allowAutofill,
          allowAgentReadCode: meta.allowReadCode,
        },
      };
    }
    this.setStatusBanner_(meta.bannerText, 'success', 2500);
  }

  protected async onCloudSyncToggleChange_(e: Event) {
    const checked = (e.currentTarget as CrToggleElement).checked;
    await sendWithPromise('setBrowseokayTotpCloudSync', checked);
    if (this.totpState_) {
      this.totpState_ = {
        ...this.totpState_,
        vault: {...this.totpState_.vault, cloudSyncEnabled: checked},
      };
    }
    this.setStatusBanner_(
        checked ? '已开启跨设备云端加密同步' : '已关闭云端同步', 'success',
        2500);
    await this.refreshBrowseokayTotpState_();
  }

  protected async onSyncVaultClick_() {
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean, error: string}>(
          'syncBrowseokayVault');
      this.setStatusBanner_(
          res.ok ? '已完成云端加密同步' : (res.error || '同步失败'),
          res.ok ? 'success' : 'error', res.ok ? 2500 : 0);
      await this.refreshBrowseokayTotpState_();
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onExportTotpClick_() {
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{
        ok: boolean,
        uris: string[],
        error: string,
      }>('exportBrowseokayTotp');
      if (res.ok) {
        this.exportedUris_ = res.uris.join('\n');
        this.setStatusBanner_(
            `已导出 ${res.uris.length} 条备份链接`, 'success', 3000);
      } else {
        this.setStatusBanner_(res.error || '导出失败', 'error');
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onCopyExportedUrisClick_() {
    if (!this.exportedUris_) {
      return;
    }
    try {
      await navigator.clipboard.writeText(this.exportedUris_);
      this.setStatusBanner_('已复制导出内容到剪贴板', 'success', 2000);
    } catch (_) {
      this.setStatusBanner_('复制失败，请手动复制', 'error');
    }
  }

  protected onCloseExportedUrisClick_() {
    this.exportedUris_ = '';
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-authenticator-page': SettingsAuthenticatorPageElement;
  }
}

customElements.define(
    SettingsAuthenticatorPageElement.is, SettingsAuthenticatorPageElement);
