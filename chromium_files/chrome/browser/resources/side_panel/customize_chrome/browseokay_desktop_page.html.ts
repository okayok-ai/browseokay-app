// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayDesktopPageElement} from './browseokay_desktop_page.js';

export function getHtml(this: BrowseokayDesktopPageElement) {
  return html`<!--_html_template_start_-->
<div class="bo-header">
  <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}">
    <h2 slot="heading">${this.getSectionHeading_()}</h2>
  </sp-heading>
</div>

<div class="bo-scroll">
  ${this.section !== 'open-target' && this.isShortcutsHidden_() ? html`
    <div class="bo-notice-bar">
      <span>已隐藏全部图标，以下设置暂不生效</span>
      <button type="button" class="bo-notice-btn"
          @click="${this.onShowShortcutsClick_}">显示图标</button>
    </div>
  ` : ''}

  ${this.section === 'layout' ? html`
  <div class="${this.isShortcutsHidden_() ? 'bo-section-disabled' : ''}">
    <div class="bo-group-title">布局密度预设</div>
    <div class="bo-seg bo-seg-3" role="radiogroup" aria-label="布局密度预设">
      ${this.getDensityPresets_().map(item => html`
        <button type="button"
            class="bo-seg-btn ${this.getActiveDensityId_() === item.id ? 'active' : ''}"
            data-id="${item.id}"
            @click="${this.onDensityPresetClick_}">${item.label}</button>
      `)}
    </div>
    <div class="bo-subhead">
      网格列数与分页将随浏览器窗口宽度与高度自动重排，不产生滚动条。
    </div>

    <hr class="bo-divider">

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">内容区宽度</span>
        <span class="bo-slider-val">${this.config.gridWidthPct || 84}%</span>
      </div>
      <input class="bo-range" type="range" min="50" max="100" step="1"
          style="${this.rangeStyle_(this.config.gridWidthPct || 84, 50, 100)}"
          .value="${String(this.config.gridWidthPct || 84)}"
          @input="${this.onGridWidthInput_}"
          @change="${this.onRangeChange_}">
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">水平间距</span>
        <span class="bo-slider-val">${this.config.gridColGap ?? 36}px</span>
      </div>
      <input class="bo-range" type="range" min="16" max="72" step="2"
          style="${this.rangeStyle_(this.config.gridColGap ?? 36, 16, 72)}"
          .value="${String(this.config.gridColGap ?? 36)}"
          @input="${this.onGridColGapInput_}"
          @change="${this.onRangeChange_}">
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">垂直间距</span>
        <span class="bo-slider-val">${this.config.gridRowGap ?? 36}px</span>
      </div>
      <input class="bo-range" type="range" min="16" max="72" step="2"
          style="${this.rangeStyle_(this.config.gridRowGap ?? 36, 16, 72)}"
          .value="${String(this.config.gridRowGap ?? 36)}"
          @input="${this.onGridRowGapInput_}"
          @change="${this.onRangeChange_}">
    </div>
  </div>
  ` : ''}

  ${this.section === 'icon' ? html`
  <div class="${this.isShortcutsHidden_() ? 'bo-section-disabled' : ''}">
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">隐藏图标名称</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.hideIconLabel)}"
          aria-label="隐藏图标名称"
          @click="${this.onHideLabelClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">图标阴影</span>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.iconShadow !== false)}"
          aria-label="图标阴影"
          @click="${this.onIconShadowClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">图标圆角</span>
        <span class="bo-slider-val">${this.config.iconRadius}%</span>
      </div>
      <input class="bo-range" type="range" min="0" max="50" step="1"
          style="${this.rangeStyle_(this.config.iconRadius, 0, 50)}"
          .value="${String(this.config.iconRadius)}"
          @input="${this.onIconRadiusInput_}"
          @change="${this.onRangeChange_}">
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">图标不透明度</span>
        <span class="bo-slider-val">${this.config.iconOpacity}%</span>
      </div>
      <input class="bo-range" type="range" min="30" max="100" step="1"
          style="${this.rangeStyle_(this.config.iconOpacity, 30, 100)}"
          .value="${String(this.config.iconOpacity)}"
          @input="${this.onIconOpacityInput_}"
          @change="${this.onRangeChange_}">
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">图标大小</span>
        <span class="bo-slider-val">${this.config.iconSize}px</span>
      </div>
      <input class="bo-range" type="range" min="48" max="96" step="1"
          style="${this.rangeStyle_(this.config.iconSize, 48, 96)}"
          .value="${String(this.config.iconSize)}"
          @input="${this.onIconSizeInput_}"
          @change="${this.onRangeChange_}">
    </div>
  </div>
  ` : ''}

  ${this.section === 'font' ? html`
  <div class="${this.isShortcutsHidden_() ? 'bo-section-disabled' : ''}">
    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">字体大小</span>
        <span class="bo-slider-val">${this.config.labelSize || 12}</span>
      </div>
      <input class="bo-range" type="range" min="10" max="20" step="1"
          style="${this.rangeStyle_(this.config.labelSize || 12, 10, 20)}"
          .value="${String(this.config.labelSize || 12)}"
          @input="${this.onLabelSizeInput_}"
          @change="${this.onRangeChange_}">
    </div>

    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">字体颜色</span>
      </div>
      <div class="font-swatch-row">
        ${this.getLabelColorPresets_().map(item => html`
          ${item === '' ? html`
            <button type="button"
                class="font-swatch-btn auto ${(this.config.labelColor || '') === '' ? 'selected' : ''}"
                title="自动" data-color=""
                @click="${this.onLabelColorClick_}">
              ${(this.config.labelColor || '') === '' ? html`
                <svg width="12" height="12" viewBox="0 0 12 12" fill="none"
                    stroke="currentColor" stroke-width="2"
                    stroke-linecap="round" stroke-linejoin="round">
                  <path d="M2.5 6.2L5 8.7 9.5 3.6"></path>
                </svg>
              ` : ''}
            </button>
          ` : html`
            <button type="button"
                class="font-swatch-btn ${(this.config.labelColor || '').toLowerCase() === item.toLowerCase() ? 'selected' : ''}"
                style="background:${item};"
                title="${item}" data-color="${item}"
                @click="${this.onLabelColorClick_}"></button>
          `}
        `)}
        <label class="font-swatch-btn rainbow ${this.isCustomLabelColor_() ? 'selected' : ''}"
            title="自定义字体颜色">
          <input type="color"
              .value="${this.config.labelColor || '#ffffff'}"
              @input="${this.onLabelColorPickerInput_}">
        </label>
      </div>
    </div>
  </div>
  ` : ''}

  ${this.section === 'animation' ? html`
    <div class="bo-group-title">翻页动画</div>
    <div class="anim-grid ${this.isShortcutsHidden_() ? 'bo-section-disabled' : ''}">
      <button type="button"
          class="anim-card ${(this.config.pageAnimation || 'slide') === 'slide' ? 'active' : ''}"
          data-anim="slide" @click="${this.onPageAnimationClick_}">
        <div class="anim-box">
          <svg width="26" height="20" viewBox="0 0 26 20" fill="currentColor">
            <rect x="4" y="3" width="18" height="14" rx="2.5"></rect>
          </svg>
        </div>
        <span>默认</span>
      </button>
      <button type="button"
          class="anim-card ${this.config.pageAnimation === 'bounce' ? 'active' : ''}"
          data-anim="bounce" @click="${this.onPageAnimationClick_}">
        <div class="anim-box">
          <svg width="32" height="20" viewBox="0 0 32 20" fill="none"
              stroke="currentColor" stroke-width="1.5" stroke-linecap="round">
            <rect x="7" y="3" width="18" height="14" rx="2.5"
                fill="currentColor" stroke="none" opacity="0.45"></rect>
            <path d="M3.5 5.5c-1 1.5 1 3 0 4.5s1 3 0 4.5"></path>
            <path d="M28.5 5.5c1 1.5-1 3 0 4.5s-1 3 0 4.5"></path>
          </svg>
        </div>
        <span>回弹</span>
      </button>
      <button type="button"
          class="anim-card ${this.config.pageAnimation === 'fade' ? 'active' : ''}"
          data-anim="fade" @click="${this.onPageAnimationClick_}">
        <div class="anim-box">
          <svg width="30" height="20" viewBox="0 0 30 20" fill="currentColor">
            <rect x="3" y="4.5" width="9" height="11" rx="2" opacity="0.28"></rect>
            <rect x="9" y="3" width="16" height="14" rx="2.5" opacity="0.68"></rect>
          </svg>
        </div>
        <span>淡入</span>
      </button>
    </div>
  ` : ''}

  ${this.section === 'open-target' ? html`
    <div class="bo-toggle-row ${this.isShortcutsHidden_() ? 'disabled' : ''}">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">在新标签页中打开网站</span>
        ${this.isShortcutsHidden_() ? html`
          <span class="bo-toggle-hint">已隐藏全部图标</span>
        ` : ''}
      </div>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.openSiteNewTab)}"
          aria-label="在新标签页中打开网站"
          ?disabled="${this.isShortcutsHidden_()}"
          @click="${this.onOpenSiteNewTabClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
    <div class="bo-toggle-row ${this.isSearchboxHidden_() ? 'disabled' : ''}">
      <div class="bo-toggle-text">
        <span class="bo-toggle-label">在新标签页中打开搜索结果</span>
        ${this.isSearchboxHidden_() ? html`
          <span class="bo-toggle-hint">已隐藏搜索框</span>
        ` : ''}
      </div>
      <button type="button" role="switch" class="bo-switch"
          aria-checked="${String(this.config.openSearchNewTab)}"
          aria-label="在新标签页中打开搜索结果"
          ?disabled="${this.isSearchboxHidden_()}"
          @click="${this.onOpenSearchNewTabClick_}">
        <span class="bo-switch-thumb"></span>
      </button>
    </div>
  ` : ''}
</div>
<!--_html_template_end_-->`;
}
