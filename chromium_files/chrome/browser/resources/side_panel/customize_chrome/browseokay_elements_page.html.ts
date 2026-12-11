// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayElementsPageElement} from './browseokay_elements_page.js';

export function getHtml(this: BrowseokayElementsPageElement) {
  return html`<!--_html_template_start_-->
<section class="bo-card">
  <sp-heading class="bo-card-head"
      @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}">
    <h2 slot="heading">${this.getHeading_()}</h2>
  </sp-heading>

  ${this.section === 'search' ? html`
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">隐藏搜索框</span>
      <cr-toggle ?checked="${!this.config.showSearchbox}"
          @change="${this.onHideSearchboxChange_}"></cr-toggle>
    </div>

    ${this.config.showSearchbox ? html`
      <div class="bo-group-title bo-section-spaced">搜索引擎</div>
      <div class="bo-chip-grid">
        ${this.getSearchEngines_().map(item => html`
          <button type="button"
              class="bo-chip ${this.isEngineSelected_(item.id) ? 'active' : ''}"
              data-engine="${item.id}" title="${item.name}"
              @click="${this.onSearchEngineClick_}">${item.name}</button>
        `)}
      </div>
      <div class="bo-caption">仅影响新标签页</div>

      <div class="bo-toggle-row bo-section-spaced">
        <span class="bo-toggle-label">保留搜索框内容</span>
        <cr-toggle ?checked="${this.config.keepSearchText}"
            @change="${this.onKeepSearchTextChange_}"></cr-toggle>
      </div>
      <div class="bo-toggle-row">
        <span class="bo-toggle-label">隐藏搜索按钮</span>
        <cr-toggle ?checked="${this.config.hideSearchButtons}"
            @change="${this.onHideSearchButtonsChange_}"></cr-toggle>
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">搜索框大小</span>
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
        <input class="bo-range" type="range" min="0" max="28" step="1"
            style="${this.rangeStyle_(this.config.searchRadius, 0, 28)}"
            .value="${String(this.config.searchRadius)}"
            @input="${this.onSearchRadiusInput_}">
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">搜索框不透明度</span>
          <span class="bo-slider-val">${this.config.searchOpacity}%</span>
        </div>
        <input class="bo-range" type="range" min="40" max="100" step="1"
            style="${this.rangeStyle_(this.config.searchOpacity, 40, 100)}"
            .value="${String(this.config.searchOpacity)}"
            @input="${this.onSearchOpacityInput_}">
      </div>
    ` : html`
      <div class="bo-notice">已隐藏新标签页搜索框，关闭上方开关即可恢复并调整其余选项。</div>
    `}
  ` : html`
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">显示顶部标识</span>
      <cr-toggle ?checked="${this.config.showHeader}"
          @change="${this.onShowHeaderChange_}"></cr-toggle>
    </div>

    <div class="bo-slider-item bo-section-spaced">
      <div class="bo-slider-head">
        <span class="bo-slider-title">屏幕缩放</span>
        <span class="bo-slider-val">${this.config.desktopZoom || 100}%</span>
      </div>
      <input class="bo-range" type="range" min="80" max="120" step="2"
          style="${this.rangeStyle_(this.config.desktopZoom || 100, 80, 120)}"
          .value="${String(this.config.desktopZoom || 100)}"
          @input="${this.onDesktopZoomInput_}">
    </div>

    <div class="bo-toggle-row bo-section-spaced">
      <span class="bo-toggle-label">隐藏全部图标</span>
      <cr-toggle ?checked="${!this.config.showShortcuts}"
          @change="${this.onHideShortcutsChange_}"></cr-toggle>
    </div>
    <div class="bo-toggle-row ${this.config.showShortcuts ? '' : 'disabled'}">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">翻页按钮</span>
        <span class="bo-toggle-hint">多于一页时显示</span>
      </div>
      <cr-toggle ?checked="${this.config.showPageArrows}"
          ?disabled="${!this.config.showShortcuts}"
          @change="${this.onShowPageArrowsChange_}"></cr-toggle>
    </div>
    <div class="bo-toggle-row">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">显示右下角按钮</span>
        ${!this.config.showCornerButton ? html`
          <span class="bo-toggle-hint">空白处右键可随时打开自定义</span>
        ` : ''}
      </div>
      <cr-toggle ?checked="${this.config.showCornerButton}"
          @change="${this.onShowCornerButtonChange_}"></cr-toggle>
    </div>
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">在右下角显示随机壁纸按钮</span>
      <cr-toggle ?checked="${this.config.showRandomFab}"
          @change="${this.onShowRandomFabChange_}"></cr-toggle>
    </div>
    ${this.modulesEnabled ? html`
      <div class="bo-toggle-row">
        <span class="bo-toggle-label">显示「继续浏览」卡片</span>
        <cr-toggle ?checked="${this.config.showCards}"
            @change="${this.onShowCardsChange_}"></cr-toggle>
      </div>
    ` : ''}
  `}
</section>
<!--_html_template_end_-->`;
}
