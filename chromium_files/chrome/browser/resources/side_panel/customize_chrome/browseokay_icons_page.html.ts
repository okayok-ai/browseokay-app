// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayIconsPageElement} from './browseokay_icons_page.js';

export function getHtml(this: BrowseokayIconsPageElement) {
  return html`<!--_html_template_start_-->
<section class="bo-card">
  <sp-heading class="bo-card-head" @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}"
      back-button-title="$i18n{backButton}">
    <h2 slot="heading">图标</h2>
  </sp-heading>

  <div class="icon-preview-strip" aria-hidden="true">
    ${this.getPreviewSamples_().map(item => html`
      <div class="icon-preview-item">
        <div class="icon-preview-tile ${this.config.iconShadow ? 'shadowed' : ''}"
            style="${this.previewTileStyle_(item.bg, item.fg)}">
          ${item.glyph}
        </div>
        ${!this.config.hideIconLabel ? html`
          <span class="icon-preview-name">${item.name}</span>
        ` : ''}
      </div>
    `)}
  </div>

  <div class="bo-group-title">图标形状</div>
  <div class="bo-seg bo-seg-3">
    <button type="button"
        class="bo-seg-btn ${this.config.iconRadius >= 45 ? 'active' : ''}"
        data-radius="50" @click="${this.onShapeClick_}">圆形</button>
    <button type="button"
        class="bo-seg-btn ${this.config.iconRadius >= 20 && this.config.iconRadius < 45 ? 'active' : ''}"
        data-radius="28" @click="${this.onShapeClick_}">圆角</button>
    <button type="button"
        class="bo-seg-btn ${this.config.iconRadius < 20 ? 'active' : ''}"
        data-radius="12" @click="${this.onShapeClick_}">方形</button>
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

  <hr class="bo-divider">

  <div class="bo-slider-item">
    <div class="bo-slider-head">
      <span class="bo-slider-title">图标圆角</span>
      <span class="bo-slider-val">${this.config.iconRadius}%</span>
    </div>
    <input class="bo-range" type="range" min="0" max="50" step="1"
        style="${this.rangeStyle_(this.config.iconRadius, 0, 50)}"
        .value="${String(this.config.iconRadius)}" @input="${this.onRadiusInput_}">
  </div>

  <div class="bo-slider-item">
    <div class="bo-slider-head">
      <span class="bo-slider-title">图标大小</span>
      <span class="bo-slider-val">${this.config.iconSize}px</span>
    </div>
    <input class="bo-range" type="range" min="40" max="68" step="2"
        style="${this.rangeStyle_(this.config.iconSize, 40, 68)}"
        .value="${String(this.config.iconSize)}" @input="${this.onSizeInput_}">
  </div>

  <div class="bo-slider-item">
    <div class="bo-slider-head">
      <span class="bo-slider-title">图标不透明度</span>
      <span class="bo-slider-val">${this.config.iconOpacity}%</span>
    </div>
    <input class="bo-range" type="range" min="55" max="100" step="1"
        style="${this.rangeStyle_(this.config.iconOpacity, 55, 100)}"
        .value="${String(this.config.iconOpacity)}" @input="${this.onOpacityInput_}">
  </div>
</section>

<section class="bo-card">
  <div class="bo-group-title">显示与特效</div>
  <div class="bo-toggle-row">
    <span class="bo-toggle-label">图标阴影</span>
    <cr-toggle ?checked="${this.config.iconShadow}"
        @change="${this.onShadowChange_}"></cr-toggle>
  </div>
  <div class="bo-toggle-row">
    <span class="bo-toggle-label">隐藏图标名称</span>
    <cr-toggle ?checked="${this.config.hideIconLabel}"
        @change="${this.onHideLabelChange_}"></cr-toggle>
  </div>
  ${(!this.config.showShortcuts || this.config.shortcutMode !== 'custom') ? html`
    <div class="bo-notice">图标样式仅在「自定义网站」开启时生效</div>
  ` : html`
    <div class="bo-hint">
      在新标签页右键任意网站图标，可编辑、替换或删除。
    </div>
  `}
</section>
<!--_html_template_end_-->`;
}
