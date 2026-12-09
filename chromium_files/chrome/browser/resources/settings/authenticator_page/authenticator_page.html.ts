// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {SettingsAuthenticatorPageElement} from './authenticator_page.js';

export function getHtml(this: SettingsAuthenticatorPageElement) {
  return html`<!--_html_template_start_-->
<settings-section page-title="Browseokay 2FA 验证器（TOTP）">
  <div>
    <div class="settings-box first">
      <div class="start">
        <div>
          内置 2FA 动态口令与端到端加密同步
          <span class="bo-totp-badge">
            ${this.totpState_?.selfTestPassed ? 'RFC 6238 自检通过' : '初始化中'}
          </span>
        </div>
        <div class="secondary">
          右键网页二维码可离线识别导入；本地通过系统钥匙串加密存储，云端仅保存客户端 AES-256-GCM 密文。
        </div>
      </div>
      <div class="bo-totp-actions">
        <cr-button @click="${this.onToggleTotpAddPanelClick_}">
          ${this.showTotpAddPanel_ ? '收起表单' : '添加 2FA 账号'}
        </cr-button>
        <cr-button @click="${this.onExportTotpClick_}" ?disabled="${this.totpBusy_}">
          导出备份
        </cr-button>
      </div>
    </div>

    ${this.showTotpAddPanel_ ? html`
      <div class="bo-totp-panel">
        <div class="bo-totp-grid">
          <input id="totpUriInput" class="bo-totp-input bo-totp-wide"
              type="text"
              placeholder="粘贴 otpauth://totp/... 或 otpauth-migration://... 链接（留空则使用下方手动填写）"
              .value="${this.totpUriInput_}"
              @input="${this.onTotpUriInput_}">
          <input id="totpIssuerInput" class="bo-totp-input"
              type="text" placeholder="服务名称（如 GitHub）"
              .value="${this.totpIssuerInput_}"
              @input="${this.onTotpIssuerInput_}">
          <input id="totpAccountInput" class="bo-totp-input"
              type="text" placeholder="账号（如 alice@example.com）"
              .value="${this.totpAccountInput_}"
              @input="${this.onTotpAccountInput_}">
          <input id="totpSecretInput" class="bo-totp-input"
              type="text" placeholder="Base32 密钥"
              .value="${this.totpSecretInput_}"
              @input="${this.onTotpSecretInput_}">
          <input id="totpDomainInput" class="bo-totp-input"
              type="text" placeholder="自动填充绑定域名（如 github.com）"
              .value="${this.totpDomainInput_}"
              @input="${this.onTotpDomainInput_}">
        </div>
        <div class="bo-totp-actions">
          <cr-button id="addTotpSubmitBtn" class="action-button"
              @click="${this.onAddTotpSubmitClick_}" ?disabled="${this.totpBusy_}">
            保存到本地验证器
          </cr-button>
        </div>
      </div>
    ` : ''}

    <div class="settings-box">
      <div class="start">
        <div>Touch ID / 系统密码保护</div>
        <div class="secondary">在网页自动填入验证码或导出密钥备份前进行本机身份确认</div>
      </div>
      <label class="bo-totp-switch">
        <input id="totpTouchIdToggle" type="checkbox"
            .checked="${this.totpState_?.requireTouchId ?? true}"
            @change="${this.onTouchIdToggleChange_}">
        <span>${this.totpState_?.requireTouchId ? '已启用' : '已关闭'}</span>
      </label>
    </div>

    ${(this.totpState_?.entries ?? []).length === 0 ? html`
      <div class="bo-totp-banner">
        暂无 2FA 账号。可点击右上角「添加 2FA 账号」，或右键任意网页二维码选择「识别二维码并添加到验证器」。
      </div>
    ` : ''}
    ${(this.totpState_?.entries ?? []).map(entry => html`
      <div class="settings-box bo-totp-row">
        <div class="start">
          <div>
            <strong>${entry.issuer || entry.account}</strong>
            ${entry.account ? html`<span class="secondary"> · ${entry.account}</span>` : ''}
            ${entry.domains.map(d => html`<span class="bo-totp-badge">${d}</span>`)}
          </div>
          <div class="secondary">
            ${entry.algorithm} · ${entry.digits} 位 · 剩余 ${entry.remainingSeconds} 秒
          </div>
        </div>
        <div class="bo-totp-code-wrap">
          <span class="bo-totp-code" data-id="${entry.id}">
            ${this.formatTotpCode_(entry.code)}
          </span>
          <cr-button data-code="${entry.code}" @click="${this.onCopyTotpCodeClick_}">
            复制
          </cr-button>
          <cr-button data-id="${entry.id}" @click="${this.onDeleteTotpClick_}"
              ?disabled="${this.totpBusy_}">
            删除
          </cr-button>
        </div>
      </div>
    `)}

    <div class="settings-box">
      <div class="start">
        <div>
          端到端加密云同步（E2EE Vault）
          <span class="bo-totp-badge">
            ${this.totpState_?.vault?.unlocked ? '已解锁同步' :
              (this.totpState_?.vault?.signedIn ? '未解锁' : '需先登录')}
          </span>
        </div>
        <div class="secondary">
          ${this.totpState_?.vault?.unlocked ?
            `密钥版本 v${this.totpState_.vault.keyVersion} · 云端版本 #${this.totpState_.vault.lastSyncVersion}` :
            '主密码仅在本地通过 PBKDF2-SHA256 派生密钥并包裹保险库主密钥，服务器无法解密您的 2FA 数据。'}
        </div>
      </div>
      <div class="bo-totp-actions">
        ${this.totpState_?.vault?.unlocked ? html`
          <cr-button @click="${this.onSyncVaultClick_}" ?disabled="${this.totpBusy_}">
            立即同步
          </cr-button>
        ` : ''}
      </div>
    </div>

    ${this.totpState_?.vault?.signedIn && !this.totpState_?.vault?.unlocked ? html`
      <div class="bo-totp-panel">
        <div class="bo-totp-grid">
          <input class="bo-totp-input bo-totp-wide" type="password"
              placeholder="${this.vaultRecoveryMode_ ? '输入 24 位恢复密钥' : '输入保险库主密码（首次创建至少 8 位）'}"
              .value="${this.vaultPassphraseInput_}"
              @input="${this.onVaultPassphraseInput_}">
        </div>
        <div class="bo-totp-actions">
          <cr-button class="action-button" @click="${this.onSetupVaultClick_}"
              ?disabled="${this.totpBusy_}">
            首次创建云端保险库
          </cr-button>
          <cr-button @click="${this.onUnlockVaultClick_}"
              ?disabled="${this.totpBusy_}">
            解锁已有云端保险库
          </cr-button>
          <label class="bo-totp-switch">
            <input type="checkbox" .checked="${this.vaultRecoveryMode_}"
                @change="${this.onVaultRecoveryModeChange_}">
            <span>使用 24 位恢复密钥解锁</span>
          </label>
        </div>
      </div>
    ` : ''}

    ${this.vaultRecoveryKeyShown_ ? html`
      <div class="bo-totp-banner">
        <strong>请离线保存 24 位恢复密钥（仅显示这一次）：</strong>
        <code class="bo-totp-mono">${this.vaultRecoveryKeyShown_}</code>
      </div>
    ` : ''}

    ${this.exportedUris_ ? html`
      <div class="bo-totp-panel">
        <textarea class="bo-totp-textarea" readonly .value="${this.exportedUris_}"></textarea>
      </div>
    ` : ''}

    ${this.totpStatusBanner_ ? html`
      <div id="totpStatusBanner" class="bo-totp-banner">${this.totpStatusBanner_}</div>
    ` : ''}
  </div>
</settings-section>
<!--_html_template_end_-->`;
}
