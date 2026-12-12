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
  ${this.section === 'header' ? html`
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">隐藏顶部标识</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(!this.config.showHeader)}"
          aria-label="隐藏顶部标识"
          @click="${this.onHideHeaderClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>

    ${this.config.showHeader ? html`
      <div class="bo-group-title bo-section-spaced">时间制式</div>
      <div class="bo-chip-grid">
        <button type="button"
            class="bo-chip ${(this.config.headerTimeFormat || 'auto') === 'auto' ? 'active' : ''}"
            data-format="auto" @click="${this.onHeaderTimeFormatClick_}">跟随系统</button>
        <button type="button"
            class="bo-chip ${this.config.headerTimeFormat === '24h' ? 'active' : ''}"
            data-format="24h" @click="${this.onHeaderTimeFormatClick_}">24 小时</button>
        <button type="button"
            class="bo-chip ${this.config.headerTimeFormat === '12h' ? 'active' : ''}"
            data-format="12h" @click="${this.onHeaderTimeFormatClick_}">12 小时</button>
      </div>

      <div class="bo-toggle-row bo-section-spaced">
        <span class="bo-toggle-label">显示秒数</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.headerShowSeconds)}"
            aria-label="显示秒数"
            @click="${this.onHeaderShowSecondsClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
      <div class="bo-toggle-row">
        <span class="bo-toggle-label">显示日期</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.headerShowDate !== false)}"
            aria-label="显示日期"
            @click="${this.onHeaderShowDateClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
      <div class="bo-toggle-row">
        <span class="bo-toggle-label">显示星期</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.headerShowWeekday !== false)}"
            aria-label="显示星期"
            @click="${this.onHeaderShowWeekdayClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">副标题文案</span>
        </div>
        <input class="edit-input" type="text" maxlength="48"
            placeholder="留空不显示，如 BROWSEOKAY"
            .value="${this.config.headerSubtitle ?? ''}"
            @input="${this.onHeaderSubtitleInput_}">
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">大小缩放</span>
          <span class="bo-slider-val">${this.config.headerSize || 100}%</span>
        </div>
        <input class="bo-range" type="range" min="60" max="150" step="1"
            title="双击恢复默认值"
            data-field="headerSize"
            style="${this.rangeStyle_(this.config.headerSize || 100, 60, 150)}"
            .value="${String(this.config.headerSize || 100)}"
            @dblclick="${this.onRangeDblclick_}"
            @input="${this.onHeaderSizeInput_}">
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">不透明度</span>
          <span class="bo-slider-val">${this.config.headerOpacity ?? 75}%</span>
        </div>
        <input class="bo-range" type="range" min="10" max="100" step="1"
            title="双击恢复默认值"
            data-field="headerOpacity"
            style="${this.rangeStyle_(this.config.headerOpacity ?? 75, 10, 100)}"
            .value="${String(this.config.headerOpacity ?? 75)}"
            @dblclick="${this.onRangeDblclick_}"
            @input="${this.onHeaderOpacityInput_}">
      </div>

      <div class="bo-toggle-row">
        <span class="bo-toggle-label">文字阴影</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.headerShadow !== false)}"
            aria-label="文字阴影"
            @click="${this.onHeaderShadowClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>

      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">文字颜色</span>
        </div>
        <div class="font-swatch-row">
          ${this.getHeaderColorPresets_().map(item => html`
            ${item === '' ? html`
              <button type="button"
                  class="font-swatch-btn auto ${(this.config.headerColor || '') === '' ? 'selected' : ''}"
                  title="自动" data-color=""
                  @click="${this.onHeaderColorClick_}">
                ${(this.config.headerColor || '') === '' ? html`
                  <svg width="12" height="12" viewBox="0 0 12 12" fill="none"
                      stroke="currentColor" stroke-width="2"
                      stroke-linecap="round" stroke-linejoin="round">
                    <path d="M2.5 6.2L5 8.7 9.5 3.6"></path>
                  </svg>
                ` : ''}
              </button>
            ` : html`
              <button type="button"
                  class="font-swatch-btn ${(this.config.headerColor || '').toLowerCase() === item.toLowerCase() ? 'selected' : ''}"
                  style="background:${item};"
                  title="${item}" data-color="${item}"
                  @click="${this.onHeaderColorClick_}"></button>
            `}
          `)}
          <label class="font-swatch-btn rainbow ${this.isCustomHeaderColor_() ? 'selected' : ''}"
              title="自定义文字颜色">
            <input type="color"
                .value="${this.config.headerColor || '#ffffff'}"
                @input="${this.onHeaderColorPickerInput_}">
          </label>
        </div>
      </div>
    ` : html`
      <div class="bo-notice">已隐藏顶部标识，关闭上方开关即可恢复并调整其余选项。</div>
    `}
  ` : ''}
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
        <span class="bo-toggle-label">显示语音搜索</span>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.showVoiceSearch)}"
            aria-label="显示语音搜索"
            @click="${this.onShowVoiceSearchClick_}">
          <span class="bo-switch-thumb"></span>
        </button>
      </div>
      <div class="bo-toggle-row">
        <div class="bo-toggle-text">
          <span class="bo-toggle-label">显示图片搜索</span>
          <span class="bo-toggle-hint">仅 Google 引擎支持</span>
        </div>
        <button type="button" role="switch" class="bo-switch"
            aria-checked="${String(this.config.showLensSearch)}"
            aria-label="显示图片搜索"
            @click="${this.onShowLensSearchClick_}">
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
        <input class="bo-range" type="range" min="10" max="100" step="1"
            title="双击恢复默认值"
            data-field="searchOpacity"
            style="${this.rangeStyle_(this.config.searchOpacity, 10, 100)}"
            .value="${String(this.config.searchOpacity)}"
            @dblclick="${this.onRangeDblclick_}"
            @input="${this.onSearchOpacityInput_}">
      </div>
    ` : html`
      <div class="bo-notice">已隐藏新标签页搜索框，关闭上方开关即可恢复并调整其余选项。</div>
    `}
  ` : ''}
  ${this.section === 'view' ? html`
    <div class="bo-toggle-row">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">显示顶部 Google 快捷栏</span>
        <span class="bo-toggle-hint">Gmail、图片、Google 应用与账号入口</span>
      </div>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.showOneGoogleBar)}"
          aria-label="显示顶部 Google 快捷栏"
          @click="${this.onShowOneGoogleBarClick_}">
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
  ` : ''}
</div>
<!--_html_template_end_-->`;
}
