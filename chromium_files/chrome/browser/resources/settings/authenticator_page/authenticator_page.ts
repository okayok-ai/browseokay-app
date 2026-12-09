// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import '../settings_page/settings_section.js';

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
      vaultPassphraseInput_: {type: String},
      vaultRecoveryMode_: {type: Boolean},
      vaultRecoveryKeyShown_: {type: String},
      totpBusy_: {type: Boolean},
      exportedUris_: {type: String},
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
  protected accessor vaultPassphraseInput_: string = '';
  protected accessor vaultRecoveryMode_: boolean = false;
  protected accessor vaultRecoveryKeyShown_: string = '';
  protected accessor totpBusy_: boolean = false;
  protected accessor exportedUris_: string = '';
  private totpTickTimer_: number|null = null;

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
  }

  // SettingsPlugin implementation
  async searchContents(query: string) {
    const searchRequest = await getSearchManager().search(query, this);
    return searchRequest.getSearchResult();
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
      this.totpStatusBanner_ =
          res.message || (res.ok ? '已添加 2FA 账号' : '添加失败');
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
    const btn = e.currentTarget as HTMLElement;
    const code = btn.dataset['code'] || '';
    if (!code) {
      return;
    }
    try {
      await navigator.clipboard.writeText(code);
      this.totpStatusBanner_ = '已复制实时验证码到剪贴板。';
    } catch (_) {
      this.totpStatusBanner_ = '复制失败，请手动复制。';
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
      this.totpStatusBanner_ = '已删除该 2FA 账号。';
      await this.refreshBrowseokayTotpState_();
    } finally {
      this.totpBusy_ = false;
    }
  }

  protected async onTouchIdToggleChange_(e: Event) {
    const checked = (e.target as HTMLInputElement).checked;
    await sendWithPromise('setBrowseokayTotpTouchId', checked);
    if (this.totpState_) {
      this.totpState_ = {...this.totpState_, requireTouchId: checked};
    }
    this.totpStatusBanner_ = checked ?
        '已开启 Touch ID / 系统密码保护。' :
        '已关闭填入与导出时的生物识别验证。';
  }

  protected onVaultPassphraseInput_(e: Event) {
    this.vaultPassphraseInput_ = (e.target as HTMLInputElement).value;
  }

  protected onVaultRecoveryModeChange_(e: Event) {
    this.vaultRecoveryMode_ = (e.target as HTMLInputElement).checked;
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
        this.totpStatusBanner_ =
            'E2EE 云端保险库已创建！请妥善保存下方 24 位恢复密钥。';
        await this.refreshBrowseokayTotpState_();
      } else {
        this.totpStatusBanner_ = res.error || '创建云端保险库失败。';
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
        this.totpStatusBanner_ = '云端保险库已解锁并完成同步。';
        await this.refreshBrowseokayTotpState_();
      } else {
        this.totpStatusBanner_ = res.error || '解锁失败。';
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
      this.totpStatusBanner_ =
          res.ok ? '已完成端到端加密同步。' : (res.error || '同步失败。');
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
        this.totpStatusBanner_ = `已导出 ${res.uris.length} 条 otpauth:// 备份。`;
      } else {
        this.totpStatusBanner_ = res.error || '导出失败。';
      }
    } finally {
      this.totpBusy_ = false;
    }
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-authenticator-page': SettingsAuthenticatorPageElement;
  }
}

customElements.define(
    SettingsAuthenticatorPageElement.is, SettingsAuthenticatorPageElement);
