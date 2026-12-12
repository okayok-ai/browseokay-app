// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySyncPageElement} from './browseokay_sync_page.js';

export function getHtml(this: BrowseokaySyncPageElement) {
  return html`<!--_html_template_start_-->
<div class="bo-header">
  <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}">
    <h2 slot="heading">云同步</h2>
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
      <span class="bo-toggle-label">与其他设备同步新标签页</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.cloudSyncEnabled)}"
          aria-label="与其他设备同步新标签页"
          @click="${this.onCloudSyncToggleClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="sync-meta-line">
      ${this.config.cloudSyncEnabled
          ? `修改设置后自动实时同步至云端 · 上次同步：${this.formatSyncTime_(this.config.lastSyncAt)}`
          : '已暂停同步，新标签页更改仅保存在本机'}
    </div>
  ` : html`
    <div class="bo-subhead">
      登录 Browseokay 账号后，可跨设备自动实时同步网站布局、分组、外观偏好与壁纸设置。
    </div>
    <button type="button" class="wall-primary-btn"
        @click="${this.onSignInClick_}">
      登录 Browseokay 账号
    </button>
  `}
</div>
<!--_html_template_end_-->`;
}
