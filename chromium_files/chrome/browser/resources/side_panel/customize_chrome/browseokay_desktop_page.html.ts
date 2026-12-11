// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayDesktopPageElement} from './browseokay_desktop_page.js';

export function getHtml(this: BrowseokayDesktopPageElement) {
  return html`<!--_html_template_start_-->
<section class="bo-card">
  <sp-heading class="bo-card-head"
      @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}">
    <h2 slot="heading">桌面</h2>
  </sp-heading>

  <div class="bo-toggle-row">
    <span class="bo-toggle-label">显示桌面网站</span>
    <cr-toggle ?checked="${this.config.showShortcuts}"
        @change="${this.onShowShortcutsChange_}"></cr-toggle>
  </div>
  <div class="bo-toggle-row">
    <span class="bo-toggle-label">在新标签页中打开</span>
    <cr-toggle ?checked="${this.config.openSiteNewTab}"
        @change="${this.onOpenNewTabChange_}"></cr-toggle>
  </div>
  <div class="bo-toggle-row">
    <span class="bo-toggle-label">隐藏网站名称</span>
    <cr-toggle ?checked="${this.config.hideIconLabel}"
        @change="${this.onHideLabelChange_}"></cr-toggle>
  </div>
</section>

<section class="bo-card ${this.config.showShortcuts ? '' : 'bo-section-disabled'}">
  <div class="bo-group-title">网格排列</div>
  <div class="layout-chip-grid-2">
    ${this.getLayoutPresets_().map(item => html`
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
              ?disabled="${this.config.customRows <= 1}"
              @click="${this.onRowsStepClick_}">-</button>
          <span class="step-val">${this.config.customRows}</span>
          <button type="button" class="step-btn" data-delta="1"
              ?disabled="${this.config.customRows >= 4}"
              @click="${this.onRowsStepClick_}">+</button>
        </div>
      </div>

      <div class="stepper-box">
        <span class="stepper-label">列数</span>
        <div class="stepper-ctrl">
          <button type="button" class="step-btn" data-delta="-1"
              ?disabled="${this.config.customCols <= 3}"
              @click="${this.onColsStepClick_}">-</button>
          <span class="step-val">${this.config.customCols}</span>
          <button type="button" class="step-btn" data-delta="1"
              ?disabled="${this.config.customCols >= 8}"
              @click="${this.onColsStepClick_}">+</button>
        </div>
      </div>
    </div>
  ` : ''}
</section>

<section class="bo-card ${this.config.showShortcuts ? '' : 'bo-section-disabled'}">
  <div class="icon-preview-strip" aria-hidden="true">
    ${this.getPreviewSamples_().map(item => html`
      <div class="icon-preview-item">
        <div class="icon-preview-tile shadowed"
            style="${this.previewTileStyle_(item.bg, item.fg)}">
          ${item.glyph}
        </div>
        ${!this.config.hideIconLabel ? html`
          <span class="icon-preview-name">${item.name}</span>
        ` : ''}
      </div>
    `)}
  </div>

  <div class="bo-group-title">图标大小</div>
  <div class="bo-seg bo-seg-3">
    <button type="button"
        class="bo-seg-btn ${this.getSizePreset_() === 'small' ? 'active' : ''}"
        data-preset="small" @click="${this.onSizePresetClick_}">小</button>
    <button type="button"
        class="bo-seg-btn ${this.getSizePreset_() === 'medium' ? 'active' : ''}"
        data-preset="medium" @click="${this.onSizePresetClick_}">中</button>
    <button type="button"
        class="bo-seg-btn ${this.getSizePreset_() === 'large' ? 'active' : ''}"
        data-preset="large" @click="${this.onSizePresetClick_}">大</button>
  </div>

  <div class="bo-group-title bo-section-spaced">图标风格</div>
  <div class="bo-seg bo-seg-3">
    <button type="button"
        class="bo-seg-btn ${this.config.iconStyle === 'original' ? 'active' : ''}"
        data-style="original" @click="${this.onStyleClick_}">原色</button>
    <button type="button"
        class="bo-seg-btn ${this.config.iconStyle === 'dark' ? 'active' : ''}"
        data-style="dark" @click="${this.onStyleClick_}">深色</button>
    <button type="button"
        class="bo-seg-btn ${this.config.iconStyle === 'tinted' ? 'active' : ''}"
        data-style="tinted" @click="${this.onStyleClick_}">主题色</button>
  </div>

  <div class="bo-group-title bo-section-spaced">图标形状</div>
  <div class="bo-seg bo-seg-3">
    <button type="button"
        class="bo-seg-btn ${this.getShapeBucket_() === 'circle' ? 'active' : ''}"
        data-radius="50" @click="${this.onShapeClick_}">圆形</button>
    <button type="button"
        class="bo-seg-btn ${this.getShapeBucket_() === 'rounded' ? 'active' : ''}"
        data-radius="26" @click="${this.onShapeClick_}">圆角</button>
    <button type="button"
        class="bo-seg-btn ${this.getShapeBucket_() === 'square' ? 'active' : ''}"
        data-radius="14" @click="${this.onShapeClick_}">方形</button>
  </div>
</section>
<!--_html_template_end_-->`;
}
