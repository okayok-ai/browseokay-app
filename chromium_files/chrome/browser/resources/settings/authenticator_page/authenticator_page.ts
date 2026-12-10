// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '../settings_page/settings_section.js';

import type {CrCheckboxElement} from 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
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

interface BrowseokayVaultStatus {
  signedIn: boolean;
  unlocked: boolean;
  hasRemoteKeyring: boolean;
  syncInProgress: boolean;
  keyVersion: number;
  lastSyncVersion: number;
  syncError: string;
}

interface BrowseokayTotpState {
  entries: BrowseokayTotpEntry[];
  vault: BrowseokayVaultStatus;
  requireTouchId: boolean;
  selfTestPassed: boolean;
}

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
      vaultPassphraseInput_: {type: String},
      vaultRecoveryMode_: {type: Boolean},
      vaultActionMode_: {type: String},
      vaultRecoveryKeyShown_: {type: String},
      totpBusy_: {type: Boolean},
      exportedUris_: {type: String},
      copiedEntryId_: {type: String},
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
  protected accessor vaultPassphraseInput_: string = '';
  protected accessor vaultRecoveryMode_: boolean = false;
  protected accessor vaultActionMode_: 'unlock'|'setup' = 'unlock';
  protected accessor vaultRecoveryKeyShown_: string = '';
  protected accessor totpBusy_: boolean = false;
  protected accessor exportedUris_: string = '';
  protected accessor copiedEntryId_: string = '';
  private totpTickTimer_: number|null = null;
  private statusTimer_: number|null = null;
  private copyTimer_: number|null = null;
  private vaultModeUserChosen_: boolean = false;

  override connectedCallback() {
    super.connectedCallback();
    this.addWebUiListener(
        'browseokay-totp-updated',
        (state: BrowseokayTotpState) => {
          this.applyTotpState_(state);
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

  private applyTotpState_(state: BrowseokayTotpState) {
    this.totpState_ = state;
    if (!this.vaultModeUserChosen_) {
      this.vaultActionMode_ =
          state.vault?.hasRemoteKeyring ? 'unlock' : 'setup';
    }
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
      this.applyTotpState_(state);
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
    return '钥匙串加密';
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

  protected getVaultBadgeText_(): string {
    if (this.totpState_?.vault?.unlocked) {
      return '已解锁同步';
    }
    if (this.totpState_?.vault?.signedIn) {
      return '未解锁';
    }
    return '未登录';
  }

  protected getVaultBadgeClass_(): string {
    if (this.totpState_?.vault?.unlocked) {
      return 'is-ready';
    }
    if (this.totpState_?.vault?.signedIn) {
      return 'is-partial';
    }
    return 'is-missing';
  }

  protected getVaultSublabel_(): string {
    const v = this.totpState_?.vault;
    if (v?.unlocked) {
      return `密钥 v${v.keyVersion} · 云端版本 #${
          v.lastSyncVersion} · 数据在本地加密后同步`;
    }
    if (v?.signedIn) {
      return '主密码仅在本地加密您的 2FA 数据，云端仅保存密文，服务器无法查看';
    }
    return '登录 Browseokay 账号后可开启跨设备端到端加密同步';
  }

  protected isVaultUnlocked_(): boolean {
    return !!this.totpState_?.vault?.unlocked;
  }

  protected showVaultAuthPanel_(): boolean {
    const v = this.totpState_?.vault;
    return !!v?.signedIn && !v.unlocked;
  }

  protected isVaultSetupMode_(): boolean {
    return this.vaultActionMode_ === 'setup';
  }

  protected getVaultInputPlaceholder_(): string {
    if (this.isVaultSetupMode_()) {
      return '设置保险库主密码（至少 8 位）';
    }
    return this.vaultRecoveryMode_ ? '输入 24 位恢复密钥' :
                                     '输入保险库主密码解锁';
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
      this.setStatusBanner_('已复制实时验证码到剪贴板', 'success', 2000);
    } catch (_) {
      this.setStatusBanner_('复制失败，请手动复制', 'error');
    }
  }

  protected async onDeleteTotpClick_(e: Event) {
    const btn = e.currentTarget as HTMLElement;
    const id = btn.dataset['id'] || '';
    if (!id) {
      return;
    }
    this.totpBusy_ = true;
    try {
      await sendWithPromise('deleteBrowseokayTotp', id);
      this.setStatusBanner_('已删除该 2FA 账号', 'success', 2500);
      await this.refreshBrowseokayTotpState_();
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
        checked ? '已开启 Touch ID / 系统密码保护' :
                  '已关闭填入与导出时的生物识别验证',
        'success', 2500);
  }

  protected onVaultPassphraseInput_(e: Event) {
    this.vaultPassphraseInput_ = (e.target as HTMLInputElement).value;
  }

  protected onVaultRecoveryModeChange_(e: Event) {
    this.vaultRecoveryMode_ = (e.currentTarget as CrCheckboxElement).checked;
  }

  protected onVaultUnlockModeClick_() {
    this.vaultModeUserChosen_ = true;
    this.vaultActionMode_ = 'unlock';
    this.vaultPassphraseInput_ = '';
  }

  protected onVaultSetupModeClick_() {
    this.vaultModeUserChosen_ = true;
    this.vaultActionMode_ = 'setup';
    this.vaultRecoveryMode_ = false;
    this.vaultPassphraseInput_ = '';
  }

  protected async onSetupVaultClick_() {
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{
        ok: boolean,
        recoveryKey: string,
        error: string,
      }>('setupBrowseokayVault', this.vaultPassphraseInput_);
      if (res.ok) {
        this.vaultRecoveryKeyShown_ = res.recoveryKey;
        this.vaultPassphraseInput_ = '';
        this.setStatusBanner_(
            '端到端加密云同步已创建，请妥善保存下方 24 位恢复密钥', 'success',
            4000);
        await this.refreshBrowseokayTotpState_();
      } else {
        this.setStatusBanner_(res.error || '创建云端保险库失败', 'error');
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onUnlockVaultClick_() {
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean, error: string}>(
          'unlockBrowseokayVault', this.vaultPassphraseInput_,
          this.vaultRecoveryMode_);
      if (res.ok) {
        this.vaultPassphraseInput_ = '';
        this.setStatusBanner_('云端保险库已解锁并完成同步', 'success', 2500);
        await this.refreshBrowseokayTotpState_();
      } else {
        this.setStatusBanner_(res.error || '解锁失败', 'error');
      }
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onSyncVaultClick_() {
    this.totpBusy_ = true;
    try {
      const res = await sendWithPromise<{ok: boolean, error: string}>(
          'syncBrowseokayVault');
      this.setStatusBanner_(
          res.ok ? '已完成端到端加密同步' : (res.error || '同步失败'),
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

  protected async onCopyRecoveryKeyClick_() {
    if (!this.vaultRecoveryKeyShown_) {
      return;
    }
    try {
      await navigator.clipboard.writeText(this.vaultRecoveryKeyShown_);
      this.setStatusBanner_('已复制 24 位恢复密钥', 'success', 2000);
    } catch (_) {
      this.setStatusBanner_('复制失败，请手动保存', 'error');
    }
  }

  protected onDismissRecoveryKeyClick_() {
    this.vaultRecoveryKeyShown_ = '';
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
