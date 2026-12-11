// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayElementsPageElement} from './browseokay_elements_page.js';

export function getHtml(this: BrowseokayElementsPageElement) {
  return html`<!--_html_template_start_-->
<section class="bo-card">
  <sp-heading class="bo-card-head" @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}"
      back-button-title="$i18n{backButton}">
    <h2 slot="heading">搜索与页面</h2>
  </sp-heading>

  <div class="bo-group-title">顶部标识</div>
  <div class="bo-seg bo-seg-3">
    <button type="button"
        class="bo-seg-btn ${this.config.headerMode === 'logo' ? 'active' : ''}"
        data-mode="logo" @click="${this.onHeaderModeClick_}">Google</button>
    <button type="button"
        class="bo-seg-btn ${this.config.headerMode === 'clock' ? 'active' : ''}"
        data-mode="clock" @click="${this.onHeaderModeClick_}">时钟</button>
    <button type="button"
        class="bo-seg-btn ${this.config.headerMode === 'hidden' ? 'active' : ''}"
        data-mode="hidden" @click="${this.onHeaderModeClick_}">隐藏</button>
  </div>

  <div class="bo-toggle-row bo-section-spaced">
    <span class="bo-toggle-label">显示右上角 Google 快捷栏</span>
    <cr-toggle ?checked="${this.config.showOneGoogleBar}"
        @change="${this.onOneGoogleBarChange_}"></cr-toggle>
  </div>
  ${this.modulesEnabled ? html`
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">显示「继续浏览」卡片</span>
      <cr-toggle ?checked="${this.config.showCards}"
          @change="${this.onShowCardsChange_}"></cr-toggle>
    </div>
  ` : ''}
</section>

<section class="bo-card">
  <div class="bo-group-title">搜索框</div>
  <div class="bo-toggle-row">
    <span class="bo-toggle-label">显示搜索框</span>
    <cr-toggle ?checked="${this.config.showSearchbox}"
        @change="${this.onShowSearchboxChange_}"></cr-toggle>
  </div>

  ${this.config.showSearchbox ? html`
    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">搜索框宽度</span>
        <span class="bo-slider-val">${this.config.searchSize}%</span>
      </div>
      <input class="bo-range" type="range" min="42" max="86" step="1"
          style="${this.rangeStyle_(this.config.searchSize, 42, 86)}"
          .value="${String(this.config.searchSize)}"
          @input="${this.onSearchSizeInput_}">
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">搜索框圆角</span>
        <span class="bo-slider-val">${this.config.searchRadius}px</span>
      </div>
      <input class="bo-range" type="range" min="8" max="28" step="1"
          style="${this.rangeStyle_(this.config.searchRadius, 8, 28)}"
          .value="${String(this.config.searchRadius)}"
          @input="${this.onSearchRadiusInput_}">
    </div>

    <div class="bo-slider-item ${this.hasWallpaper ? '' : 'disabled'}">
      <div class="bo-slider-head">
        <span class="bo-slider-title">毛玻璃浓度</span>
        <span class="bo-slider-val">${this.config.searchOpacity}%</span>
      </div>
      <input class="bo-range" type="range" min="40" max="100" step="1"
          ?disabled="${!this.hasWallpaper}"
          style="${this.rangeStyle_(this.config.searchOpacity, 40, 100)}"
          .value="${String(this.config.searchOpacity)}"
          @input="${this.onSearchOpacityInput_}">
    </div>
    ${!this.hasWallpaper ? html`
      <div class="bo-notice">毛玻璃浓度仅在使用壁纸时生效</div>
    ` : ''}
  ` : html`
    <div class="bo-notice">已隐藏新标签页搜索框</div>
  `}
</section>
<!--_html_template_end_-->`;
}
