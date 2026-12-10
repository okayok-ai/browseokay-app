// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayWallpaperPageElement} from './browseokay_wallpaper_page.js';

export function getHtml(this: BrowseokayWallpaperPageElement) {
  return html`<!--_html_template_start_-->
${!this.isInGridView_() ? html`
  <section class="bo-card">
    <sp-heading class="bo-card-head"
        @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}"
        back-button-title="$i18n{backButton}">
      <h2 slot="heading">壁纸</h2>
    </sp-heading>

    <div class="wall-preview ${this.wallpaper ? '' : 'empty'}"
        style="${this.getPreviewStyle_()}">
      <div class="wall-preview-badge">
        ${this.wallpaper ? this.wallpaper.title : '纯色默认背景'}
      </div>
      ${this.wallpaper?.url ? html`
        <button type="button" class="wall-download-btn"
            title="下载当前壁纸" @click="${this.onDownloadClick_}">
          下载
        </button>
      ` : ''}
    </div>

    <div class="wall-btn-grid">
      <button type="button" class="wall-action-btn"
          @click="${this.onUploadClick_}">上传本地壁纸</button>
      <button type="button" class="wall-action-btn"
          @click="${this.onDailyWallpaperBtnClick_}">今日精选</button>
      <button type="button" class="wall-action-btn"
          @click="${this.onRandomWallpaperClick_}">随机一张</button>
      <button type="button" class="wall-action-btn"
          @click="${this.onClearWallpaperClick_}">恢复纯色默认</button>
    </div>
    <input id="wallpaperFileInput" type="file" accept="image/*" hidden
        @change="${this.onFileInputChange_}">

    <div class="bo-toggle-row">
      <span class="bo-toggle-label">每日自动换图</span>
      <cr-toggle ?checked="${this.dailyWallpaper}"
          @change="${this.onDailyToggleChange_}"></cr-toggle>
    </div>
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">右下角随机切换按钮</span>
      <cr-toggle ?checked="${this.config.showRandomFab}"
          @change="${this.onShowRandomFabChange_}"></cr-toggle>
    </div>
  </section>

  <section class="bo-card">
    <div class="bo-group-title">画面调校</div>
    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">压暗遮罩</span>
        <span class="bo-slider-val">${this.dim}%</span>
      </div>
      <input class="bo-range" type="range" min="0" max="70" step="2"
          .value="${String(this.dim)}" @input="${this.onDimInput_}">
    </div>
    <div class="bo-slider-item">
      <div class="bo-slider-head">
        <span class="bo-slider-title">背景模糊</span>
        <span class="bo-slider-val">${this.blurPx}px</span>
      </div>
      <input class="bo-range" type="range" min="0" max="20" step="1"
          .value="${String(this.blurPx)}" @input="${this.onBlurInput_}">
    </div>
  </section>

  <section class="bo-card">
    <div class="bo-group-title">精选壁纸合集</div>
    ${this.searchEnabled_ ? html`
      <form class="wall-search-form" @submit="${this.onSearchSubmit_}">
        <input class="wall-search-input" type="text"
            placeholder="搜索精选或 Pixabay 壁纸…"
            .value="${this.searchQuery_}"
            @input="${this.onSearchInput_}">
        <button type="submit" class="wall-search-submit">搜索</button>
      </form>
    ` : ''}
    ${this.errorMessage_ ? html`
      <div class="wall-error">${this.errorMessage_}</div>
    ` : ''}
    ${this.loading_ ? html`
      <div class="wall-status">正在加载合集…</div>
    ` : html`
      <div class="col-grid">
        ${this.collections_.map(item => html`
          <button type="button" class="col-card" data-id="${item.id}"
              @click="${this.onCollectionClick_}">
            <div class="col-thumb" style="${this.getCollectionThumbStyle_(item)}"></div>
            <div class="col-name">${item.name}</div>
          </button>
        `)}
      </div>
    `}
  </section>
` : html`
  <section class="bo-card">
    <sp-heading class="bo-card-head"
        @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}"
        back-button-title="$i18n{backButton}">
      <h2 slot="heading">${this.getHeadingText_()}</h2>
    </sp-heading>
    ${this.searchResults_ ? html`
      <div class="wall-results-bar">
        <span>搜索结果 (${this.getDisplayedWallpapers_().length})</span>
        <button type="button" class="wall-clear-link"
            @click="${this.onClearSearchClick_}">返回合集</button>
      </div>
    ` : ''}
    <div class="item-grid">
      ${this.getDisplayedWallpapers_().map((item, index) => html`
        <button type="button"
            class="item-tile ${this.wallpaper?.id === item.id ? 'active' : ''}"
            data-index="${index}" @click="${this.onItemClick_}"
            title="${item.title}">
          <div class="item-thumb" style="${this.getItemThumbStyle_(item)}"></div>
          <div class="item-title">${item.title}</div>
        </button>
      `)}
    </div>
  </section>
`}
<!--_html_template_end_-->`;
}
