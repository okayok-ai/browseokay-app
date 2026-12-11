// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayLayoutPageElement} from './browseokay_layout_page.js';
import {LAYOUT_PRESETS} from './browseokay_ntp_shared.js';

export function getHtml(this: BrowseokayLayoutPageElement) {
  return html`<!--_html_template_start_-->
<section class="bo-card">
  <sp-heading class="bo-card-head" @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}"
      back-button-title="$i18n{backButton}">
    <h2 slot="heading">布局</h2>
  </sp-heading>

  <div class="bo-toggle-row">
    <span class="bo-toggle-label">显示网站快捷方式</span>
    <cr-toggle ?checked="${this.config.showShortcuts}"
        @change="${this.onShowShortcutsChange_}"></cr-toggle>
  </div>

  ${this.config.showShortcuts ? html`
    <div class="bo-group-title bo-section-spaced">网站来源</div>
    <div class="bo-seg bo-seg-2">
      <button type="button"
          class="bo-seg-btn ${this.config.shortcutMode === 'custom' ? 'active' : ''}"
          data-mode="custom" @click="${this.onShortcutModeClick_}">自定义网站</button>
      <button type="button"
          class="bo-seg-btn ${this.config.shortcutMode === 'top' ? 'active' : ''}"
          data-mode="top" @click="${this.onShortcutModeClick_}">最常访问的网站</button>
    </div>

    ${this.config.shortcutMode === 'custom' ? html`
      <div class="bo-toggle-row bo-section-spaced">
        <span class="bo-toggle-label">在新标签页中打开网站</span>
        <cr-toggle ?checked="${this.config.openSiteNewTab}"
            @change="${this.onOpenNewTabChange_}"></cr-toggle>
      </div>
    ` : html`
      <div class="bo-notice">最常访问由浏览器按访问频率自动单行展示</div>
    `}
  ` : html`
    <div class="bo-notice">已隐藏新标签页快捷方式</div>
  `}
</section>

${this.config.showShortcuts && this.config.shortcutMode === 'custom' ? html`
  <section class="bo-card">
    <div class="bo-group-title">网格排列</div>
    <div class="layout-chip-grid">
      ${LAYOUT_PRESETS.map(item => html`
        <button type="button"
            class="layout-chip ${this.config.layoutId === item.id ? 'active' : ''}"
            data-id="${item.id}" @click="${this.onPresetClick_}">
          ${item.label}
        </button>
      `)}
    </div>

    ${this.config.layoutId === 'custom' ? html`
      <div class="stepper-row">
        <div class="stepper-box">
          <span class="stepper-label">行数</span>
          <div class="stepper-ctrl">
            <button type="button" class="step-btn" data-delta="-1"
                ?disabled="${(this.config.customRows || 2) <= 1}"
                @click="${this.onRowsStepClick_}">-</button>
            <span class="step-val">${this.config.customRows}</span>
            <button type="button" class="step-btn" data-delta="1"
                ?disabled="${(this.config.customRows || 2) >= 4}"
                @click="${this.onRowsStepClick_}">+</button>
          </div>
        </div>
        <div class="stepper-box">
          <span class="stepper-label">列数</span>
          <div class="stepper-ctrl">
            <button type="button" class="step-btn" data-delta="-1"
                ?disabled="${(this.config.customCols || 5) <= 3}"
                @click="${this.onColsStepClick_}">-</button>
            <span class="step-val">${this.config.customCols}</span>
            <button type="button" class="step-btn" data-delta="1"
                ?disabled="${(this.config.customCols || 5) >= 8}"
                @click="${this.onColsStepClick_}">+</button>
          </div>
        </div>
      </div>
    ` : ''}

    <div class="bo-group-title bo-section-spaced">图标间距</div>
    <div class="bo-seg bo-seg-3">
      <button type="button"
          class="bo-seg-btn ${this.config.iconDensity === 'compact' ? 'active' : ''}"
          data-density="compact" @click="${this.onDensityClick_}">紧凑</button>
      <button type="button"
          class="bo-seg-btn ${this.config.iconDensity === 'normal' ? 'active' : ''}"
          data-density="normal" @click="${this.onDensityClick_}">默认</button>
      <button type="button"
          class="bo-seg-btn ${this.config.iconDensity === 'relaxed' ? 'active' : ''}"
          data-density="relaxed" @click="${this.onDensityClick_}">宽松</button>
    </div>
  </section>
` : ''}
<!--_html_template_end_-->`;
}
