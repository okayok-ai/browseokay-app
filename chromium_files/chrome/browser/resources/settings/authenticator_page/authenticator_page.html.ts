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
          支持自动识别 2FA 二维码、工具栏一键扫码填码与系统钥匙串加密存储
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
          点击右上角「添加 2FA 账号」，或在网页二维码页面点工具栏 2FA 图标 / 右键「扫描 2FA 二维码」
        </div>
      </div>
    ` : ''}

    ${(this.totpState_?.entries ?? []).map(entry => html`
      <div class="settings-box bo-totp-row bo-totp-entry-row">
        <div class="bo-totp-avatar" aria-hidden="true">
          ${this.getEntryInitial_(entry)}
        </div>
        <div class="start bo-totp-row-info bo-totp-entry-info">
          <div class="bo-totp-entry-title">${this.getEntryTitle_(entry)}</div>
          <div class="bo-totp-entry-sub"
              title="${this.getEntrySubtitle_(entry)}">
            ${this.getEntrySubtitle_(entry)}
          </div>
        </div>
        <div class="bo-totp-entry-right">
          <div class="bo-totp-code-group">
            <button
                class="bo-totp-code-btn ${this.isCountdownLow_(entry) ? 'is-low' : ''}"
                type="button"
                data-id="${entry.id}"
                data-code="${entry.code}"
                title="点击复制验证码"
                @click="${this.onCopyTotpCodeClick_}">
              ${this.formatTotpCode_(entry.code)}
            </button>
            <div class="bo-totp-timer-group">
              <svg class="bo-totp-ring-svg" viewBox="0 0 20 20"
                  width="16" height="16" aria-hidden="true">
                <circle class="bo-totp-ring-track" cx="10" cy="10" r="7.5">
                </circle>
                <circle
                    class="bo-totp-ring-arc ${this.isCountdownLow_(entry) ? 'is-low' : ''}"
                    cx="10" cy="10" r="7.5"
                    stroke-dasharray="47.12"
                    stroke-dashoffset="${this.getRingDashOffset_(entry)}">
                </circle>
              </svg>
              <span
                  class="bo-totp-timer-sec ${this.isCountdownLow_(entry) ? 'is-low' : ''}">
                ${entry.remainingSeconds}s
              </span>
            </div>
          </div>
          <div class="bo-totp-icon-actions">
            <button
                class="bo-totp-icon-btn ${this.copiedEntryId_ === entry.id ? 'is-copied' : ''}"
                type="button"
                data-id="${entry.id}"
                data-code="${entry.code}"
                title="${this.copiedEntryId_ === entry.id ? '已复制' : '复制验证码'}"
                aria-label="复制验证码"
                @click="${this.onCopyTotpCodeClick_}">
              ${this.copiedEntryId_ === entry.id ? html`
                <svg viewBox="0 0 20 20" width="18" height="18"
                    fill="none" stroke="currentColor" stroke-width="1.8"
                    stroke-linecap="round" stroke-linejoin="round"
                    aria-hidden="true">
                  <polyline points="4.5 10.5 8.5 14.5 15.5 6.5"></polyline>
                </svg>
              ` : html`
                <svg viewBox="0 0 20 20" width="18" height="18"
                    fill="none" stroke="currentColor" stroke-width="1.6"
                    stroke-linecap="round" stroke-linejoin="round"
                    aria-hidden="true">
                  <rect x="7" y="7" width="9" height="10" rx="1.6"></rect>
                  <path d="M4.5 13H4a1.5 1.5 0 0 1-1.5-1.5V4A1.5 1.5 0 0 1 4 2.5h7.5A1.5 1.5 0 0 1 13 4v.5"></path>
                </svg>
              `}
            </button>
            <button
                class="bo-totp-icon-btn is-danger"
                type="button"
                data-id="${entry.id}"
                title="删除"
                aria-label="删除"
                ?disabled="${this.totpBusy_}"
                @click="${this.onDeleteTotpClick_}">
              <svg viewBox="0 0 20 20" width="18" height="18"
                  fill="none" stroke="currentColor" stroke-width="1.6"
                  stroke-linecap="round" stroke-linejoin="round"
                  aria-hidden="true">
                <path d="M3.5 5.5h13"></path>
                <path d="M8 3.2h4"></path>
                <path d="M5.5 5.5l.8 10.2a1.4 1.4 0 0 0 1.4 1.3h4.6a1.4 1.4 0 0 0 1.4-1.3l.8-10.2"></path>
              </svg>
            </button>
          </div>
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

<settings-section page-title="安全与云同步">
  <div>
    <div class="settings-box first bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">生物识别 / 系统密码保护</div>
        <div class="secondary">手动填入验证码、导出备份或永久删除 2FA 账号前进行本机身份验证（Touch ID / Windows Hello / 系统密码）</div>
      </div>
      <cr-toggle id="totpTouchIdToggle"
          .checked="${this.isTouchIdEnabled_()}"
          aria-label="生物识别 / 系统密码保护"
          @change="${this.onTouchIdToggleChange_}">
      </cr-toggle>
    </div>

    <div class="settings-box bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">
          <span>AI Agent 访问权限</span>
          <span id="totpAgentPermBadge"
              class="bo-totp-pill ${this.getAgentPermissionBadgeClass_()}">
            ${this.getAgentPermissionBadgeText_()}
          </span>
        </div>
        <div class="secondary">${this.getAgentPermissionSublabel_()}</div>
      </div>
      <select id="totpAgentPermSelect"
          class="md-select bo-totp-select"
          aria-label="AI Agent 访问权限"
          .value="${this.getAgentPermissionMode_()}"
          @change="${this.onAgentPermissionChange_}">
        <option value="autofill"
            ?selected="${this.getAgentPermissionMode_() === 'autofill'}">
          仅自动填入（推荐）
        </option>
        <option value="full"
            ?selected="${this.getAgentPermissionMode_() === 'full'}">
          完全访问
        </option>
        <option value="deny"
            ?selected="${this.getAgentPermissionMode_() === 'deny'}">
          禁止访问
        </option>
      </select>
    </div>

    <div class="settings-box bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">
          <span>云端加密同步</span>
          <span id="totpCloudSyncBadge"
              class="bo-totp-pill ${this.getVaultBadgeClass_()}">
            ${this.getVaultBadgeText_()}
          </span>
        </div>
        <div class="secondary">${this.getVaultSublabel_()}</div>
      </div>
      <div class="bo-totp-actions">
        ${this.isSyncNowVisible_() ? html`
          <cr-button id="syncNowBtn" @click="${this.onSyncVaultClick_}"
              ?disabled="${this.totpBusy_}">
            立即同步
          </cr-button>
        ` : ''}
        <cr-toggle id="totpCloudSyncToggle"
            .checked="${this.isCloudSyncEnabled_()}"
            ?disabled="${this.isCloudSyncToggleDisabled_()}"
            aria-label="云端加密同步"
            @change="${this.onCloudSyncToggleChange_}">
        </cr-toggle>
      </div>
    </div>
  </div>
</settings-section>

<settings-section id="totpTrashSection" page-title="回收站">
  <div>
    <div class="settings-box first bo-totp-row">
      <div class="start bo-totp-row-info">
        <div class="bo-totp-title-line">
          <span>最近删除</span>
          ${this.getDeletedEntries_().length > 0 ? html`
            <span class="bo-totp-trash-count">${this.getDeletedEntries_().length} 个账号</span>
          ` : ''}
        </div>
        <div class="secondary">
          ${this.getDeletedEntries_().length > 0
              ? '已删除的 2FA 账号将在此保留 30 天，到期后自动永久清除'
              : '暂无已删除的 2FA 账号；删除后的条目将在此保留 30 天并可随时恢复'}
        </div>
      </div>
      ${this.getDeletedEntries_().length > 0 ? html`
        <div class="bo-totp-actions">
          <cr-button id="purgeAllBtn"
              @click="${this.onPurgeAllClick_}"
              ?disabled="${this.totpBusy_}">
            清空回收站
          </cr-button>
        </div>
      ` : ''}
    </div>
    ${this.getDeletedEntries_().map(item => html`
      <div class="settings-box bo-totp-row bo-totp-trash-row">
        <div class="bo-totp-avatar is-muted" aria-hidden="true">
          ${this.getDeletedInitial_(item)}
        </div>
        <div class="start bo-totp-row-info bo-totp-entry-info">
          <div class="bo-totp-entry-title is-muted">
            ${this.getDeletedTitle_(item)}
          </div>
          <div class="bo-totp-entry-sub"
              title="${this.getDeletedSubtitle_(item)}">
            ${this.getDeletedSubtitle_(item)}
          </div>
        </div>
        <div class="bo-totp-trash-actions">
          <button class="bo-totp-text-action"
              type="button"
              data-id="${item.id}"
              ?disabled="${this.totpBusy_}"
              @click="${this.onRestoreTotpClick_}">
            恢复
          </button>
          <button class="bo-totp-icon-btn is-danger"
              type="button"
              data-id="${item.id}"
              title="永久删除"
              aria-label="永久删除"
              ?disabled="${this.totpBusy_}"
              @click="${this.onPurgeTotpClick_}">
            <svg viewBox="0 0 20 20" width="16" height="16"
                fill="none" stroke="currentColor" stroke-width="1.6"
                stroke-linecap="round" stroke-linejoin="round"
                aria-hidden="true">
              <path d="M5.5 5.5l9 9"></path>
              <path d="M14.5 5.5l-9 9"></path>
            </svg>
          </button>
        </div>
      </div>
    `)}
  </div>
</settings-section>

${this.showPurgeAllDialog_ ? html`
  <cr-dialog id="purgeAllConfirmDialog" show-on-attach close-text="关闭"
      @close="${this.onPurgeAllDialogClose_}">
    <div slot="title">清空回收站？</div>
    <div slot="body" class="bo-totp-delete-body">
      <p>确定要永久删除回收站中的全部 ${this.getDeletedEntries_().length} 个 2FA 账号吗？</p>
      <p class="bo-totp-delete-warn">
        删除后无法恢复，且不会关闭目标网站的两步验证。请确认已在网站解绑或另行备份密钥。
      </p>
    </div>
    <div slot="button-container">
      <cr-button class="cancel-button"
          @click="${this.onCancelPurgeAllClick_}"
          ?disabled="${this.totpBusy_}">
        取消
      </cr-button>
      <cr-button class="action-button bo-totp-confirm-delete-btn"
          @click="${this.onConfirmPurgeAllClick_}"
          ?disabled="${this.totpBusy_}">
        ${this.isTouchIdEnabled_() ? '验证并清空' : '永久清空'}
      </cr-button>
    </div>
  </cr-dialog>
` : ''}

${this.pendingDeleteEntry_ ? html`
  <cr-dialog id="deleteConfirmDialog" show-on-attach close-text="关闭"
      @close="${this.onDeleteConfirmDialogClose_}">
    <div slot="title">移至“最近删除”？</div>
    <div slot="body" class="bo-totp-delete-body">
      <p>确定要将 <strong>${this.getDeleteTargetLabel_()}</strong> 移至“最近删除”吗？</p>
      <p class="bo-totp-delete-warn">
        移出后本机及其他同步设备将停止生成该账号验证码，且不会关闭目标网站的两步验证。条目将在回收站保留 30 天，期间可随时恢复，到期后自动永久清除。
      </p>
    </div>
    <div slot="button-container">
      <cr-button class="cancel-button"
          @click="${this.onCancelDeleteClick_}"
          ?disabled="${this.totpBusy_}">
        取消
      </cr-button>
      <cr-button class="action-button bo-totp-confirm-delete-btn"
          @click="${this.onConfirmDeleteTotpClick_}"
          ?disabled="${this.totpBusy_}">
        移至最近删除
      </cr-button>
    </div>
  </cr-dialog>
` : ''}

${this.pendingPurgeEntry_ ? html`
  <cr-dialog id="purgeConfirmDialog" show-on-attach close-text="关闭"
      @close="${this.onPurgeConfirmDialogClose_}">
    <div slot="title">永久删除 2FA 账号？</div>
    <div slot="body" class="bo-totp-delete-body">
      <p>确定要永久删除 <strong>${this.getPurgeTargetLabel_()}</strong> 吗？</p>
      <p class="bo-totp-delete-warn">
        删除后无法恢复，且不会关闭目标网站的两步验证。请确认已在网站解绑或另行备份密钥。
      </p>
    </div>
    <div slot="button-container">
      <cr-button class="cancel-button"
          @click="${this.onCancelPurgeClick_}"
          ?disabled="${this.totpBusy_}">
        取消
      </cr-button>
      <cr-button class="action-button bo-totp-confirm-delete-btn"
          @click="${this.onConfirmPurgeTotpClick_}"
          ?disabled="${this.totpBusy_}">
        ${this.isTouchIdEnabled_() ? '验证并永久删除' : '永久删除'}
      </cr-button>
    </div>
  </cr-dialog>
` : ''}
<!--_html_template_end_-->`;
}
