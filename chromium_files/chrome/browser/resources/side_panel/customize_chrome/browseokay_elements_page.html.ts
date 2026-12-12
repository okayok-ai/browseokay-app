// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayElementsPageElement} from './browseokay_elements_page.js';

export function getHtml(this: BrowseokayElementsPageElement) {
  return html`<!--_html_template_start_-->
<div class="bo-header">
  <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}">
    <h2 slot="heading">${this.getHeading_()}</h2>
  </sp-heading>
</div>

<div class="bo-scroll">
  ${this.section === 'search' ? html`
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">隐藏搜索框</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(!this.config.showSearchbox)}"
          aria-label="隐藏搜索框"
          @click="${this.onHideSearchboxClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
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
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.keepSearchText)}"
            aria-label="保留搜索框内容"
            @click="${this.onKeepSearchTextClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
      <div class="bo-toggle-row">
        <span class="bo-toggle-label">隐藏搜索按钮</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.hideSearchButtons)}"
            aria-label="隐藏搜索按钮"
            @click="${this.onHideSearchButtonsClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">搜索框大小</span>
          <span class="bo-slider-val">${this.config.searchSize}%</span>
        </div>
        <input class="bo-range" type="range" min="42" max="86" step="1"
            title="双击恢复默认值"
            data-field="searchSize"
            style="${this.rangeStyle_(this.config.searchSize, 42, 86)}"
            .value="${String(this.config.searchSize)}"
            @dblclick="${this.onRangeDblclick_}"
            @input="${this.onSearchSizeInput_}">
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">搜索框圆角</span>
          <span class="bo-slider-val">${this.config.searchRadius}px</span>
        </div>
        <input class="bo-range" type="range" min="0" max="28" step="1"
            title="双击恢复默认值"
            data-field="searchRadius"
            style="${this.rangeStyle_(this.config.searchRadius, 0, 28)}"
            .value="${String(this.config.searchRadius)}"
            @dblclick="${this.onRangeDblclick_}"
            @input="${this.onSearchRadiusInput_}">
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">搜索框不透明度</span>
          <span class="bo-slider-val">${this.config.searchOpacity}%</span>
        </div>
        <input class="bo-range" type="range" min="40" max="100" step="1"
            title="双击恢复默认值"
            data-field="searchOpacity"
            style="${this.rangeStyle_(this.config.searchOpacity, 40, 100)}"
            .value="${String(this.config.searchOpacity)}"
            @dblclick="${this.onRangeDblclick_}"
            @input="${this.onSearchOpacityInput_}">
      </div>
    ` : html`
      <div class="bo-notice">已隐藏新标签页搜索框，关闭上方开关即可恢复并调整其余选项。</div>
    `}
  ` : html`
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">显示顶部标识</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.showHeader)}"
          aria-label="显示顶部标识"
          @click="${this.onShowHeaderClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">隐藏全部图标</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(!this.config.showShortcuts)}"
          aria-label="隐藏全部图标"
          @click="${this.onHideShortcutsClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="bo-toggle-row ${this.config.showShortcuts ? '' : 'disabled'}">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">翻页按钮</span>
        <span class="bo-toggle-hint">多于一页时显示</span>
      </div>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.showPageArrows)}"
          aria-label="翻页按钮"
          ?disabled="${!this.config.showShortcuts}"
          @click="${this.onShowPageArrowsClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="bo-toggle-row">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">显示右下角按钮</span>
        ${!this.config.showCornerButton ? html`
          <span class="bo-toggle-hint">空白处右键可随时打开自定义</span>
        ` : ''}
      </div>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.showCornerButton)}"
          aria-label="显示右下角按钮"
          @click="${this.onShowCornerButtonClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">在右下角显示随机壁纸按钮</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.showRandomFab)}"
          aria-label="在右下角显示随机壁纸按钮"
          @click="${this.onShowRandomFabClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    ${this.modulesEnabled ? html`
      <div class="bo-toggle-row">
        <span class="bo-toggle-label">显示「继续浏览」卡片</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.showCards)}"
            aria-label="显示继续浏览卡片"
            @click="${this.onShowCardsClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
    ` : ''}
  `}
</div>
<!--_html_template_end_-->`;
}
