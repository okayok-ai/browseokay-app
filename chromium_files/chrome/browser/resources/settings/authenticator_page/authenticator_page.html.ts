// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {SettingsAuthenticatorPageElement} from './authenticator_page.js';

export function getHtml(this: SettingsAuthenticatorPageElement) {
  return html`<!--_html_template_start_-->
<settings-section page-title="2FA 验证器">
  <div>
    <div class="settings-box first bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">
          <span>动态口令（TOTP）</span>
          <span class="bo-totp-pill ${this.getHeaderBadgeClass_()}">
            ${this.getHeaderBadgeText_()}
          </span>
        </div>
        <div class="secondary">
          右键网页二维码可离线识别导入，支持自动填充与系统钥匙串加密存储
        </div>
      </div>
      <div class="bo-totp-actions">
        <cr-button class="action-button"
            @click="${this.onToggleTotpAddPanelClick_}">
          ${this.showTotpAddPanel_ ? '收起表单' : '添加 2FA 账号'}
        </cr-button>
        <cr-button @click="${this.onExportTotpClick_}"
            ?disabled="${this.totpBusy_ || !this.hasEntries_()}">
          导出备份
        </cr-button>
      </div>
    </div>

    ${this.showTotpAddPanel_ ? html`
      <div class="bo-totp-panel">
        <div class="bo-totp-field-group">
          <div class="bo-totp-field-label">通过迁移或绑定链接快速导入</div>
          <input id="totpUriInput" class="bo-totp-input"
              type="text"
              placeholder="粘贴 otpauth://totp/... 或 otpauth-migration://... 链接"
              .value="${this.totpUriInput_}"
              @input="${this.onTotpUriInput_}">
        </div>
        <div class="bo-totp-subdivider">或手动填写密钥信息</div>
        <div class="bo-totp-grid">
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
              type="text" placeholder="自动填充域名（如 github.com）"
              .value="${this.totpDomainInput_}"
              @input="${this.onTotpDomainInput_}">
        </div>
        <div class="bo-totp-panel-footer">
          <cr-button @click="${this.onCancelTotpAddClick_}"
              ?disabled="${this.totpBusy_}">
            取消
          </cr-button>
          <cr-button id="addTotpSubmitBtn" class="action-button"
              @click="${this.onAddTotpSubmitClick_}"
              ?disabled="${this.totpBusy_}">
            保存到验证器
          </cr-button>
        </div>
      </div>
    ` : ''}

    ${this.showEmptyState_() ? html`
      <div class="bo-totp-empty">
        <div class="bo-totp-empty-title">暂无 2FA 账号</div>
        <div class="bo-totp-empty-sub">
          点击右上角「添加 2FA 账号」，或右键网页二维码选择「识别二维码并添加到验证器」
        </div>
      </div>
    ` : ''}

    ${(this.totpState_?.entries ?? []).map(entry => html`
      <div class="settings-box bo-totp-row">
        <div class="start bo-totp-row-info">
          <div class="bo-totp-title-line">
            <span class="bo-totp-issuer">${entry.issuer || entry.account}</span>
            ${entry.account ? html`
              <span class="secondary">${entry.account}</span>
            ` : ''}
            ${entry.domains.map(d => html`
              <span class="bo-totp-pill is-domain">${d}</span>
            `)}
          </div>
          <div class="bo-totp-entry-meta">
            <span>${entry.algorithm} · ${entry.digits} 位 · 剩余 ${entry.remainingSeconds} 秒</span>
            <div class="bo-totp-progress-track">
              <div class="bo-totp-progress-fill ${this.isCountdownLow_(entry) ? 'is-low' : ''}"
                  style="width: ${this.getCountdownPercent_(entry)}%"></div>
            </div>
          </div>
        </div>
        <div class="bo-totp-code-wrap">
          <button class="bo-totp-code-btn ${this.isCountdownLow_(entry) ? 'is-low' : ''}"
              type="button"
              data-id="${entry.id}"
              data-code="${entry.code}"
              title="点击复制验证码"
              @click="${this.onCopyTotpCodeClick_}">
            ${this.formatTotpCode_(entry.code)}
          </button>
          <cr-button data-id="${entry.id}" data-code="${entry.code}"
              @click="${this.onCopyTotpCodeClick_}">
            ${this.copiedEntryId_ === entry.id ? '已复制' : '复制'}
          </cr-button>
          <cr-button data-id="${entry.id}" @click="${this.onDeleteTotpClick_}"
              ?disabled="${this.totpBusy_}">
            删除
          </cr-button>
        </div>
      </div>
    `)}

    ${this.exportedUris_ ? html`
      <div class="bo-totp-panel">
        <div class="bo-totp-panel-header">
          <span>已导出的 2FA 备份链接（请离线妥善保存）</span>
          <div class="bo-totp-actions">
            <cr-button @click="${this.onCopyExportedUrisClick_}">一键复制</cr-button>
            <cr-button @click="${this.onCloseExportedUrisClick_}">关闭</cr-button>
          </div>
        </div>
        <textarea class="bo-totp-textarea" readonly
            .value="${this.exportedUris_}"></textarea>
      </div>
    ` : ''}

    ${this.totpStatusBanner_ ? html`
      <div id="totpStatusBanner"
          class="bo-totp-banner ${this.getStatusBannerClass_()}">
        ${this.totpStatusBanner_}
      </div>
    ` : ''}
  </div>
</settings-section>

<settings-section page-title="安全与端到端云同步">
  <div>
    <div class="settings-box first bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">Touch ID / 系统密码保护</div>
        <div class="secondary">自动填入验证码或导出备份前进行本机身份验证</div>
      </div>
      <cr-toggle id="totpTouchIdToggle"
          .checked="${this.isTouchIdEnabled_()}"
          aria-label="Touch ID / 系统密码保护"
          @change="${this.onTouchIdToggleChange_}">
      </cr-toggle>
    </div>

    <div class="settings-box bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">
          <span>端到端加密云同步</span>
          <span class="bo-totp-pill ${this.getVaultBadgeClass_()}">
            ${this.getVaultBadgeText_()}
          </span>
        </div>
        <div class="secondary">${this.getVaultSublabel_()}</div>
      </div>
      <div class="bo-totp-actions">
        ${this.isVaultUnlocked_() ? html`
          <cr-button @click="${this.onSyncVaultClick_}"
              ?disabled="${this.totpBusy_}">
            立即同步
          </cr-button>
        ` : ''}
      </div>
    </div>

    ${this.showVaultAuthPanel_() ? html`
      <div class="bo-totp-panel">
        <div class="bo-totp-mode-tabs" role="tablist" aria-label="云端保险库操作">
          <button type="button"
              class="bo-totp-mode-tab ${!this.isVaultSetupMode_() ? 'is-active' : ''}"
              @click="${this.onVaultUnlockModeClick_}">
            解锁已有保险库
          </button>
          <button type="button"
              class="bo-totp-mode-tab ${this.isVaultSetupMode_() ? 'is-active' : ''}"
              @click="${this.onVaultSetupModeClick_}">
            首次创建保险库
          </button>
        </div>

        <div class="bo-totp-vault-form">
          <input class="bo-totp-input bo-totp-vault-input" type="password"
              placeholder="${this.getVaultInputPlaceholder_()}"
              .value="${this.vaultPassphraseInput_}"
              @input="${this.onVaultPassphraseInput_}">
          ${this.isVaultSetupMode_() ? html`
            <cr-button class="action-button"
                @click="${this.onSetupVaultClick_}"
                ?disabled="${this.totpBusy_}">
              创建云端保险库
            </cr-button>
          ` : html`
            <cr-button class="action-button"
                @click="${this.onUnlockVaultClick_}"
                ?disabled="${this.totpBusy_}">
              解锁并同步
            </cr-button>
          `}
        </div>

        ${!this.isVaultSetupMode_() ? html`
          <cr-checkbox .checked="${this.vaultRecoveryMode_}"
              @change="${this.onVaultRecoveryModeChange_}">
            使用 24 位恢复密钥解锁
          </cr-checkbox>
        ` : html`
          <div class="secondary">
            主密码仅保存在本机内存中用于派生密钥；创建后请务必离线保存生成的 24 位恢复密钥。
          </div>
        `}
      </div>
    ` : ''}

    ${this.vaultRecoveryKeyShown_ ? html`
      <div class="bo-totp-recovery-box">
        <div class="bo-totp-panel-header">
          <strong>请离线保存 24 位恢复密钥（仅显示这一次）</strong>
          <div class="bo-totp-actions">
            <cr-button @click="${this.onCopyRecoveryKeyClick_}">复制恢复密钥</cr-button>
            <cr-button @click="${this.onDismissRecoveryKeyClick_}">我已保存</cr-button>
          </div>
        </div>
        <code class="bo-totp-mono">${this.vaultRecoveryKeyShown_}</code>
      </div>
    ` : ''}
  </div>
</settings-section>
<!--_html_template_end_-->`;
}
