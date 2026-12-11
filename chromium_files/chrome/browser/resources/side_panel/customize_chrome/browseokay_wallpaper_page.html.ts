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
      ${this.wallpaper ? html`
        <div class="wall-preview-actions">
          ${this.wallpaper.url ? html`
            <button type="button" class="wall-overlay-btn"
                title="下载当前壁纸" @click="${this.onDownloadClick_}">
              下载
            </button>
          ` : ''}
          <button type="button" class="wall-overlay-btn"
              title="恢复纯色默认" @click="${this.onClearWallpaperClick_}">
            清除
          </button>
        </div>
      ` : ''}
    </div>

    <div class="wall-btn-row">
      <button type="button" class="wall-action-btn"
          ?disabled="${this.busyAction_ !== ''}"
          @click="${this.onUploadClick_}">
        <svg viewBox="0 0 16 16" fill="none" stroke="currentColor"
            stroke-width="1.5" stroke-linecap="round"
            stroke-linejoin="round" aria-hidden="true">
          <path d="M8 10.5V3.2M5.2 5.8L8 3l2.8 2.8"></path>
          <path d="M2.8 11.2v1.6a1 1 0 0 0 1 1h8.4a1 1 0 0 0 1-1v-1.6"></path>
        </svg>
        <span>上传图片</span>
      </button>
      <button type="button" class="wall-action-btn"
          ?disabled="${this.busyAction_ !== ''}"
          @click="${this.onDailyWallpaperBtnClick_}">
        <svg viewBox="0 0 16 16" fill="none" stroke="currentColor"
            stroke-width="1.5" stroke-linecap="round"
            stroke-linejoin="round" aria-hidden="true">
          <circle cx="8" cy="8" r="3"></circle>
          <path d="M8 2v1.4M8 12.6V14M2 8h1.4M12.6 8H14M3.8 3.8l1 1M11.2 11.2l1 1M12.2 3.8l-1 1M4.8 11.2l-1 1"></path>
        </svg>
        <span>${this.busyAction_ === 'daily' ? '获取中…' : '今日精选'}</span>
      </button>
      <button type="button" class="wall-action-btn"
          ?disabled="${this.busyAction_ !== ''}"
          @click="${this.onRandomWallpaperClick_}">
        <svg viewBox="0 0 16 16" fill="none" stroke="currentColor"
            stroke-width="1.5" stroke-linecap="round"
            stroke-linejoin="round" aria-hidden="true">
          <path d="M2.5 5h2.6l5.8 6h2.6"></path>
          <path d="M11.7 3.3L13.6 5l-1.9 1.7"></path>
          <path d="M2.5 11h2.6l5.8-6h2.6"></path>
          <path d="M11.7 9.3L13.6 11l-1.9 1.7"></path>
        </svg>
        <span>${this.busyAction_ === 'random' ? '获取中…' : '随机一张'}</span>
      </button>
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
    <div class="bo-slider-item ${this.wallpaper ? '' : 'disabled'}">
      <div class="bo-slider-head">
        <span class="bo-slider-title">压暗遮罩</span>
        <span class="bo-slider-val">${this.dim}%</span>
      </div>
      <input class="bo-range" type="range" min="0" max="70" step="2"
          ?disabled="${!this.wallpaper}"
          style="${this.rangeStyle_(this.dim, 0, 70)}"
          .value="${String(this.dim)}" @input="${this.onDimInput_}">
    </div>
    <div class="bo-slider-item ${this.wallpaper ? '' : 'disabled'}">
      <div class="bo-slider-head">
        <span class="bo-slider-title">背景模糊</span>
        <span class="bo-slider-val">${this.blurPx}px</span>
      </div>
      <input class="bo-range" type="range" min="0" max="20" step="1"
          ?disabled="${!this.wallpaper}"
          style="${this.rangeStyle_(this.blurPx, 0, 20)}"
          .value="${String(this.blurPx)}" @input="${this.onBlurInput_}">
    </div>
    ${!this.wallpaper ? html`
      <div class="bo-notice">选择壁纸后可调节压暗与模糊</div>
    ` : ''}
  </section>

  <section class="bo-card">
    <div class="bo-group-title">精选壁纸合集</div>
    ${this.searchEnabled_ ? html`
      <form class="wall-search-form" @submit="${this.onSearchSubmit_}">
        <input class="wall-search-input" type="text"
            placeholder="搜索精选或 Pixabay 壁纸…"
            .value="${this.searchQuery_}"
            @input="${this.onSearchInput_}">
        <button type="submit" class="wall-search-submit"
            ?disabled="${this.busyAction_ === 'search'}">
          ${this.busyAction_ === 'search' ? '搜索中…' : '搜索'}
        </button>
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
    ${this.searchResults_ !== null ? html`
      <div class="wall-results-bar">
        <span>共 ${this.getDisplayedWallpapers_().length} 张结果</span>
        <button type="button" class="wall-clear-link"
            @click="${this.onClearSearchClick_}">返回合集</button>
      </div>
    ` : ''}
    ${this.getDisplayedWallpapers_().length === 0 ? html`
      <div class="wall-empty">未找到匹配的壁纸</div>
    ` : html`
      <div class="item-grid">
        ${this.getDisplayedWallpapers_().map((item, index) => html`
          <button type="button"
              class="item-tile ${this.wallpaper?.id === item.id ? 'active' : ''}"
              data-index="${index}" @click="${this.onItemClick_}"
              title="${item.title}">
            <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
              ${this.wallpaper?.id === item.id ? html`
                <span class="item-check" aria-hidden="true">
                  <svg viewBox="0 0 12 12" fill="none" stroke="currentColor"
                      stroke-width="2" stroke-linecap="round"
                      stroke-linejoin="round">
                    <path d="M2.5 6.2L5 8.7 9.5 3.6"></path>
                  </svg>
                </span>
              ` : ''}
            </div>
            <div class="item-title">${item.title}</div>
          </button>
        `)}
      </div>
    `}
  </section>
`}
<!--_html_template_end_-->`;
}
