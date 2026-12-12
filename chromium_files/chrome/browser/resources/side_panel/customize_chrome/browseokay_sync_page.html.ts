// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySyncPageElement} from './browseokay_sync_page.js';

export function getHtml(this: BrowseokaySyncPageElement) {
  return html`<!--_html_template_start_-->
${this.viewMode_ === 'main' ? html`
  <div class="bo-header">
    <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">同步与备份</h2>
    </sp-heading>
  </div>

  <div class="bo-scroll">

    ${this.account_.signedIn ? html`
      <div class="sync-account-bar">
        <div class="sync-account-avatar">
          ${this.getAccountAvatarSrc_() ? html`
            <img class="sync-avatar-img" src="${this.getAccountAvatarSrc_()}"
                alt="" @error="${this.onAvatarError_}">
          ` : html`
            <span>${this.getAccountInitial_()}</span>
          `}
        </div>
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
        <span class="bo-toggle-label">实时云端同步</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.cloudSyncEnabled)}"
            aria-label="实时云端同步"
            @click="${this.onCloudSyncToggleClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
      <div class="sync-meta-line">
        修改设置后自动实时同步至云端 · 上次同步：${this.formatSyncTime_(this.config.lastSyncAt)}
      </div>

      <hr class="bo-divider">

      <div class="bo-toggle-row">
        <span class="bo-toggle-label">定时备份</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.autoBackupEnabled)}"
            aria-label="定时备份"
            @click="${this.onAutoBackupToggleClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
      ${this.config.autoBackupEnabled ? html`
        <div class="sync-interval-row">
          <span class="sync-interval-prefix">每隔</span>
          <div class="sync-interval-stepper">
            <button type="button" class="sync-step-btn" data-delta="-1"
                aria-label="减少"
                ?disabled="${this.config.autoBackupValue <= 1}"
                @click="${this.onAutoBackupStepClick_}">−</button>
            <input class="sync-step-input" type="number" min="1"
                max="${this.getAutoBackupMaxValue_()}"
                aria-label="备份间隔数值"
                .value="${String(this.config.autoBackupValue)}"
                @change="${this.onAutoBackupValueChange_}">
            <button type="button" class="sync-step-btn" data-delta="1"
                aria-label="增加"
                ?disabled="${this.config.autoBackupValue >= this.getAutoBackupMaxValue_()}"
                @click="${this.onAutoBackupStepClick_}">+</button>
          </div>
          <div class="sync-unit-group" role="radiogroup" aria-label="备份频率单位">
            <button type="button"
                class="sync-unit-btn ${this.config.autoBackupUnit === 'hour' ? 'active' : ''}"
                data-unit="hour"
                @click="${this.onAutoBackupUnitClick_}">小时</button>
            <button type="button"
                class="sync-unit-btn ${this.config.autoBackupUnit === 'day' ? 'active' : ''}"
                data-unit="day"
                @click="${this.onAutoBackupUnitClick_}">天</button>
            <button type="button"
                class="sync-unit-btn ${this.config.autoBackupUnit === 'week' ? 'active' : ''}"
                data-unit="week"
                @click="${this.onAutoBackupUnitClick_}">周</button>
          </div>
        </div>
        <div class="sync-meta-line">
          每 ${this.config.autoBackupValue} ${this.getAutoBackupUnitLabel_()}自动在云端留存历史快照，可随时回滚
        </div>
      ` : html`
        <div class="sync-meta-line">
          已关闭定时备份，仍可随时点击下方「立即备份」手动创建恢复节点
        </div>
      `}

      <hr class="bo-divider">

      <div class="sync-action-row">
        <button type="button" class="sync-link-btn"
            @click="${this.onManageSnapshotsClick_}">
          <span>历史备份时间线</span>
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
        登录 Browseokay 账号后，可跨设备实时同步网站布局、外观偏好与壁纸设置，并在云端保留历史备份时间线。
      </div>
      <button type="button" class="wall-primary-btn"
          @click="${this.onSignInClick_}">
        登录 Browseokay 账号
      </button>
    `}

    ${this.statusMessage_ ? html`
      <div class="sync-toast">${this.statusMessage_}</div>
    ` : ''}
  </div>
` : html`
  <div class="bo-header">
    <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">历史备份时间线</h2>
    </sp-heading>
  </div>

  <div class="bo-scroll">
    <div class="snap-section-head">
      <span class="snap-section-title">保留最近 3 个手动与 3 个定时节点</span>
      <button type="button" class="sync-mini-btn"
          ?disabled="${this.busy_}"
          @click="${this.onBackupNowClick_}">
        ${this.busy_ ? '备份中…' : '立即备份'}
      </button>
    </div>

    ${this.loadingSnapshots_ ? html`
      <div class="wall-status">正在读取历史备份节点…</div>
    ` : html`
      ${this.getTimelineSnapshots_().length === 0 ? html`
        <div class="wall-empty">暂无历史备份节点</div>
      ` : html`
        <div class="timeline-list">
          ${this.getTimelineSnapshots_().map(item => html`
            <div class="timeline-item">
              <span class="timeline-dot ${item.kind === 'manual' ? 'manual' : 'auto'}"></span>
              <div class="timeline-card">
                <div class="timeline-info">
                  <div class="timeline-head">
                    <span class="timeline-badge ${item.kind === 'manual' ? 'manual' : 'auto'}">
                      ${item.kind === 'manual' ? '手动备份' : '定时备份'}
                    </span>
                    ${item.site_count > 0 ? html`
                      <span class="timeline-count">${item.site_count} 个网站</span>
                    ` : ''}
                  </div>
                  <div class="timeline-time">${this.formatNodeTime_(item.created_at)}</div>
                </div>
                <button type="button" class="sync-mini-btn"
                    ?disabled="${this.busy_}"
                    data-id="${item.id}"
                    @click="${this.onRestoreSnapshotClick_}">恢复</button>
              </div>
            </div>
          `)}
        </div>
      `}
    `}

    ${this.statusMessage_ ? html`
      <div class="sync-toast">${this.statusMessage_}</div>
    ` : ''}
  </div>
`}
<!--_html_template_end_-->`;
}
