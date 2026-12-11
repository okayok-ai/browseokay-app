// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySyncPageElement} from './browseokay_sync_page.js';

export function getHtml(this: BrowseokaySyncPageElement) {
  return html`<!--_html_template_start_-->
<input id="backupFileInput" type="file" accept="application/json,.json" hidden
    @change="${this.onBackupFileChange_}">

${this.viewMode_ === 'main' ? html`
  <section class="bo-card">
    <sp-heading class="bo-card-head"
        @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">同步与备份</h2>
    </sp-heading>

    ${this.account_.signedIn ? html`
      <div class="sync-account-bar">
        <div class="sync-account-meta">
          <span class="sync-account-name">
            ${this.account_.name || this.account_.email || 'Browseokay 账号'}
          </span>
          ${this.account_.email ? html`
            <span class="sync-account-sub">${this.account_.email}</span>
          ` : ''}
        </div>
      </div>

      <div class="bo-toggle-row">
        <span class="bo-toggle-label">与其他设备保持同步</span>
        <cr-toggle ?checked="${this.config.cloudSyncEnabled}"
            @change="${this.onCloudSyncToggleChange_}"></cr-toggle>
      </div>
      <div class="sync-meta-line">
        上次同步时间：${this.formatSyncTime_(this.config.lastSyncAt)}
      </div>

      <hr class="bo-divider">

      <div class="sync-action-row">
        <button type="button" class="sync-link-btn"
            @click="${this.onManageSnapshotsClick_}">
          <span>管理历史备份节点</span>
          <cr-icon icon="cr:chevron-right"></cr-icon>
        </button>
        <button type="button" class="sync-mini-btn"
            ?disabled="${this.busy_}"
            @click="${this.onBackupNowClick_}">
          <svg width="14" height="14" viewBox="0 0 24 24" fill="none"
              stroke="currentColor" stroke-width="2" stroke-linecap="round"
              stroke-linejoin="round" aria-hidden="true">
            <path d="M12 16V4"></path>
            <polyline points="7 9 12 4 17 9"></polyline>
            <path d="M20 16.5A4.5 4.5 0 0 0 17.5 8h-1.26A7 7 0 1 0 4 14.9"></path>
          </svg>
          <span>${this.busy_ ? '备份中…' : '立即备份'}</span>
        </button>
      </div>
    ` : html`
      <div class="bo-subhead">
        登录 Browseokay 账号后，可跨设备自动同步网站布局、外观偏好与壁纸设置，并保留云端历史备份节点。
      </div>
      <button type="button" class="wall-primary-btn"
          @click="${this.onSignInClick_}">
        登录 Browseokay 账号
      </button>
    `}
  </section>

  <section class="bo-card">
    <div class="bo-group-title">备份与恢复</div>
    <button type="button" class="backup-item-btn"
        @click="${this.onExportBackupClick_}">
      <span>
        <span class="backup-item-title">导出备份数据</span>
        <span class="backup-item-sub">从当前本地数据导出 JSON 备份</span>
      </span>
      <cr-icon icon="cr:chevron-right"></cr-icon>
    </button>
    <button type="button" class="backup-item-btn"
        @click="${this.onImportBackupClick_}">
      <span>
        <span class="backup-item-title">导入备份数据</span>
        <span class="backup-item-sub">从备份文件恢复桌面与网站数据</span>
      </span>
      <cr-icon icon="cr:chevron-right"></cr-icon>
    </button>
    <button type="button" class="backup-item-btn"
        @click="${this.onRepairDataClick_}">
      <span>
        <span class="backup-item-title">修复数据</span>
        <span class="backup-item-sub">清理重复项并找回异常或损坏的设置</span>
      </span>
      <cr-icon icon="cr:chevron-right"></cr-icon>
    </button>

    ${this.statusMessage_ ? html`
      <div class="sync-toast">${this.statusMessage_}</div>
    ` : ''}
  </section>
` : html`
  <section class="bo-card">
    <sp-heading class="bo-card-head"
        @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">历史备份节点列表</h2>
    </sp-heading>

    <div class="bo-subhead">
      我们至多为您保留 3 个手动备份节点与 3 个自动备份节点
    </div>

    ${this.loadingSnapshots_ ? html`
      <div class="wall-status">正在读取历史备份节点…</div>
    ` : html`
      <div class="snap-section-head">
        <span class="snap-section-title">手动备份</span>
        <button type="button" class="sync-mini-btn"
            ?disabled="${this.busy_}"
            @click="${this.onBackupNowClick_}">立即备份</button>
      </div>
      ${this.manualSnapshots_.length === 0 ? html`
        <div class="wall-empty">暂无手动备份节点</div>
      ` : html`
        ${this.manualSnapshots_.map(item => html`
          <div class="snap-row">
            <span class="snap-time">${this.formatNodeTime_(item.created_at)}</span>
            <button type="button" class="sync-mini-btn"
                ?disabled="${this.busy_}"
                data-id="${item.id}"
                @click="${this.onRestoreSnapshotClick_}">从此节点恢复</button>
          </div>
        `)}
      `}

      <hr class="bo-divider">

      <div class="snap-section-head">
        <span class="snap-section-title">定时备份</span>
      </div>
      ${this.autoSnapshots_.length === 0 ? html`
        <div class="wall-empty">暂无自动备份节点</div>
      ` : html`
        ${this.autoSnapshots_.map(item => html`
          <div class="snap-row">
            <span class="snap-time">${this.formatNodeTime_(item.created_at)}</span>
            <button type="button" class="sync-mini-btn"
                ?disabled="${this.busy_}"
                data-id="${item.id}"
                @click="${this.onRestoreSnapshotClick_}">从此节点恢复</button>
          </div>
        `)}
      `}
    `}

    ${this.statusMessage_ ? html`
      <div class="sync-toast">${this.statusMessage_}</div>
    ` : ''}
  </section>
`}
<!--_html_template_end_-->`;
}
