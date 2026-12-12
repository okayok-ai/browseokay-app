// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayWallpaperPageElement} from './browseokay_wallpaper_page.js';

export function getHtml(this: BrowseokayWallpaperPageElement) {
  return html`<!--_html_template_start_-->
<input id="wallpaperFileInput" type="file" accept="image/*" hidden
    @change="${this.onFileInputChange_}">

${this.viewMode_ === 'main' ? html`
  <div class="bo-header">
    <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">壁纸</h2>
    </sp-heading>
  </div>

  <div class="bo-scroll">

    <div class="wall-preview ${this.wallpaper ? '' : 'empty'}"
        style="${this.getPreviewStyle_()}">
      ${this.wallpaper ? html`
        ${this.getPreviewAttribution_() ? html`
          <div class="wall-preview-credit"
              title="${this.getPreviewAttribution_()}">
            ${this.getPreviewAttribution_()}
          </div>
        ` : ''}
        <div class="wall-preview-actions">
          <button type="button"
              class="wall-preview-icon-btn ${this.isCurrentWallpaperFavorite_() ? 'faved' : ''}"
              title="${this.isCurrentWallpaperFavorite_() ? '取消收藏' : '收藏当前壁纸'}"
              aria-label="${this.isCurrentWallpaperFavorite_() ? '取消收藏' : '收藏当前壁纸'}"
              @click="${this.onToggleCurrentFavoriteClick_}">
            <svg viewBox="0 0 16 16"
                fill="${this.isCurrentWallpaperFavorite_() ? 'currentColor' : 'none'}"
                stroke="currentColor" stroke-width="1.5" aria-hidden="true">
              <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
            </svg>
          </button>
          <button type="button" class="wall-preview-icon-btn"
              title="恢复纯色默认" aria-label="清除壁纸"
              @click="${this.onClearWallpaperClick_}">
            <svg viewBox="0 0 16 16" fill="none" stroke="currentColor"
                stroke-width="1.5" stroke-linecap="round"
                stroke-linejoin="round" aria-hidden="true">
              <path d="M3 4.5h10M6 4.5V3a1 1 0 0 1 1-1h2a1 1 0 0 1 1 1v1.5M5 4.5l.6 8.2a1 1 0 0 0 1 .8h2.8a1 1 0 0 0 1-.8L11 4.5"></path>
            </svg>
          </button>
        </div>
      ` : html`
        <div class="wall-preview-badge">纯色默认背景</div>
      `}
    </div>
    ${this.wallpaper ? html`
      <div class="wall-preview-caption" title="${this.wallpaper.title || ''}">
        ${this.wallpaper.title || '自定义壁纸'}
      </div>
    ` : ''}

    ${this.isPhotoWallpaper_() ? html`
      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">背景压暗</span>
          <span class="bo-slider-val">${this.dim}%</span>
        </div>
        <input class="bo-range" type="range" min="0" max="70" step="2"
            title="双击恢复默认值"
            style="${this.rangeStyle_(this.dim, 0, 70)}"
            .value="${String(this.dim)}"
            @dblclick="${this.onDimDblclick_}"
            @input="${this.onDimInput_}">
      </div>
      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">背景模糊</span>
          <span class="bo-slider-val">${this.blurPx}px</span>
        </div>
        <input class="bo-range" type="range" min="0" max="20" step="1"
            title="双击恢复默认值"
            style="${this.rangeStyle_(this.blurPx, 0, 20)}"
            .value="${String(this.blurPx)}"
            @dblclick="${this.onBlurDblclick_}"
            @input="${this.onBlurInput_}">
      </div>
      <hr class="bo-divider">
    ` : ''}

    <button type="button" class="wall-primary-btn"
        @click="${this.onOpenGalleryClick_}">
      浏览壁纸库
    </button>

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
        <span>上传本地图片</span>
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
        <span>${this.busyAction_ === 'random' ? '获取中…' : '立即换一张'}</span>
      </button>
    </div>

    ${this.errorMessage_ ? html`
      <div class="wall-error">${this.errorMessage_}</div>
    ` : ''}

    <hr class="bo-divider">

    <div class="bo-group-title">自动更换壁纸</div>
    <div class="bo-seg bo-seg-4">
      <button type="button"
          class="bo-seg-btn ${this.getAutoInterval_() === 'never' ? 'active' : ''}"
          data-interval="never" @click="${this.onAutoIntervalClick_}">不自动换</button>
      <button type="button"
          class="bo-seg-btn ${this.getAutoInterval_() === 'hourly' ? 'active' : ''}"
          data-interval="hourly" @click="${this.onAutoIntervalClick_}">每小时</button>
      <button type="button"
          class="bo-seg-btn ${this.getAutoInterval_() === 'daily' ? 'active' : ''}"
          data-interval="daily" @click="${this.onAutoIntervalClick_}">每天</button>
      <button type="button"
          class="bo-seg-btn ${this.getAutoInterval_() === 'weekly' ? 'active' : ''}"
          data-interval="weekly" @click="${this.onAutoIntervalClick_}">每周</button>
    </div>

    ${this.getAutoInterval_() !== 'never' ? html`
      <div class="bo-group-title bo-section-spaced">轮换来源</div>
      <div class="bo-chip-grid">
        ${this.getRotationSources_().map(item => html`
          <button type="button"
              class="bo-chip ${this.isRotationSourceActive_(item.id) ? 'active' : ''}"
              data-source="${item.id}" title="${item.label}"
              @click="${this.onRotationSourceClick_}">${item.label}</button>
        `)}
      </div>
      <div class="bo-caption">「立即换一张」也会从该来源获取</div>
    ` : ''}
  </div>
` : html`
  <div class="bo-header has-tabs">
    <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">壁纸库</h2>
    </sp-heading>
    <div class="bo-tabs" role="tablist">
      <button type="button" role="tab"
          class="bo-tab ${this.galleryTab_ === 'pick' ? 'active' : ''}"
          aria-selected="${this.galleryTab_ === 'pick'}"
          data-tab="pick" @click="${this.onGalleryTabClick_}">精选壁纸</button>
      <button type="button" role="tab"
          class="bo-tab ${this.galleryTab_ === 'sources' ? 'active' : ''}"
          aria-selected="${this.galleryTab_ === 'sources'}"
          data-tab="sources" @click="${this.onGalleryTabClick_}">壁纸源</button>
    </div>
  </div>

  <div id="galleryScroll" class="bo-scroll">

    ${this.galleryTab_ === 'pick' ? html`
      <div class="wall-pill-row">
        ${this.getPickSubTabs_().map(item => html`
          <button type="button"
              class="wall-pill ${this.pickSubTab_ === item.id ? 'active' : ''}"
              data-sub="${item.id}"
              @click="${this.onPickSubTabClick_}">${item.label}</button>
        `)}
      </div>

      ${this.pickSubTab_ === 'curated' || this.pickSubTab_ === 'studio' ? html`
        <div class="wall-color-row">
          ${this.getColorFilters_().map(item => html`
            <button type="button"
                class="wall-color-dot ${this.curatedColor_ === item.id ? 'selected' : ''}"
                style="background:${item.hex};"
                title="${item.label}" aria-label="${item.label}"
                data-color="${item.id}"
                @click="${this.onCuratedColorClick_}"></button>
          `)}
        </div>
        <div class="wall-tag-row">
          ${this.getCuratedTags_().map(item => html`
            <button type="button"
                class="wall-tag-chip ${this.curatedTag_ === item.id ? 'active' : ''}"
                data-tag="${item.id}"
                @click="${this.onCuratedTagClick_}">${item.label}</button>
          `)}
        </div>
      ` : ''}

      ${this.pickSubTab_ === 'local' ? html`
        <button type="button" class="wall-primary-btn"
            @click="${this.onUploadClick_}">
          从电脑选择图片
        </button>
        ${this.wallpaper?.type === 'local' ? html`
          <div class="wall-lib-subhead">当前使用中的本地壁纸</div>
          <div class="wall-preview" style="${this.getPreviewStyle_()}">
            <div class="wall-preview-badge">${this.wallpaper.title}</div>
          </div>
        ` : html`
          <div class="bo-notice">支持 JPG、PNG、WebP，仅保存在本机。</div>
        `}
      ` : html`
        ${this.isCatalogPending_() ? html`
          ${this.catalogLoading_ ? html`
            <div class="wall-status">正在加载 5K 精选壁纸…</div>
          ` : html`
            <div class="wall-error-box">
              <span>${this.catalogError_}</span>
              <button type="button" @click="${this.onRetryCatalogClick_}">重试</button>
            </div>
          `}
        ` : html`${this.getPickItems_().length === 0 ? html`
          <div class="wall-empty">${this.getPickEmptyText_()}</div>
        ` : html`
          <div class="item-grid">
            ${this.getPickItems_().map(item => html`
              <div class="item-tile ${this.isActiveItem_(item) ? 'active' : ''}"
                  role="button" tabindex="0" data-id="${item.id}"
                  title="${item.title}" aria-label="${item.title}"
                  @click="${this.onItemClick_}"
                  @keydown="${this.onItemKeydown_}">
                <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
                  <button type="button"
                      class="item-fav-btn ${this.isFavorite_(item.id) ? 'faved' : ''}"
                      data-id="${item.id}"
                      aria-label="${this.isFavorite_(item.id) ? '取消收藏' : '收藏壁纸'}"
                      @click="${this.onToggleFavoriteClick_}">
                    <svg viewBox="0 0 16 16"
                        fill="${this.isFavorite_(item.id) ? 'currentColor' : 'none'}"
                        stroke="currentColor" stroke-width="1.5">
                      <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
                    </svg>
                  </button>
                  ${this.isActiveItem_(item) ? html`
                    <span class="item-check" aria-hidden="true">
                      <svg viewBox="0 0 12 12" fill="none" stroke="currentColor"
                          stroke-width="2" stroke-linecap="round"
                          stroke-linejoin="round">
                        <path d="M2.5 6.2L5 8.7 9.5 3.6"></path>
                      </svg>
                    </span>
                  ` : ''}
                </div>
              </div>
            `)}
          </div>
        `}`}
      `}
    ` : html`
      <div class="wall-provider-grid">
        ${this.getProviders_().map(item => html`
          <button type="button"
              class="wall-provider-card ${this.browseProvider_ === item.id ? 'active' : ''}"
              data-provider="${item.id}"
              @click="${this.onProviderClick_}">
            <span class="wall-provider-name">${item.name}</span>
            <span class="wall-provider-desc">${item.description}</span>
          </button>
        `)}
      </div>

      <form class="wall-search-form" @submit="${this.onProviderSearchSubmit_}">
        <input class="wall-search-input" type="text"
            placeholder="在 ${this.getBrowseProviderInfo_().name} 中搜索…"
            .value="${this.providerQuery_}"
            @input="${this.onProviderSearchInput_}">
        <button type="submit" class="wall-search-submit"
            ?disabled="${this.providerLoading_}">搜索</button>
      </form>

      ${this.getBrowseProviderInfo_().supportsColor ? html`
        <div class="wall-color-row">
          ${this.getColorFilters_().map(item => html`
            <button type="button"
                class="wall-color-dot ${this.providerColor_ === item.id ? 'selected' : ''}"
                style="background:${item.hex};"
                title="${item.label}" aria-label="${item.label}"
                data-color="${item.id}"
                @click="${this.onProviderColorClick_}"></button>
          `)}
        </div>
      ` : ''}

      <div class="wall-tag-row">
        ${this.getBrowseProviderInfo_().tags.map(item => html`
          <button type="button"
              class="wall-tag-chip ${this.providerTag_ === item.id ? 'active' : ''}"
              data-tag="${item.id}"
              @click="${this.onProviderTagClick_}">${item.label}</button>
        `)}
      </div>

      ${this.providerError_ ? html`
        <div class="wall-error-box">
          <span>${this.providerError_}</span>
          <button type="button" @click="${this.onRetryProviderClick_}">重试</button>
        </div>
      ` : ''}

      ${this.providerItems_.length > 0 ? html`
        <div class="item-grid">
          ${this.providerItems_.map(item => html`
            <div class="item-tile ${this.isActiveItem_(item) ? 'active' : ''}"
                role="button" tabindex="0" data-id="${item.id}"
                title="${item.title}" aria-label="${item.title}"
                @click="${this.onItemClick_}"
                @keydown="${this.onItemKeydown_}">
              <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
                <button type="button"
                    class="item-fav-btn ${this.isFavorite_(item.id) ? 'faved' : ''}"
                    data-id="${item.id}"
                    aria-label="${this.isFavorite_(item.id) ? '取消收藏' : '收藏壁纸'}"
                    @click="${this.onToggleFavoriteClick_}">
                  <svg viewBox="0 0 16 16"
                      fill="${this.isFavorite_(item.id) ? 'currentColor' : 'none'}"
                      stroke="currentColor" stroke-width="1.5">
                    <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
                  </svg>
                </button>
                ${this.isActiveItem_(item) ? html`
                  <span class="item-check" aria-hidden="true">
                    <svg viewBox="0 0 12 12" fill="none" stroke="currentColor"
                        stroke-width="2" stroke-linecap="round"
                        stroke-linejoin="round">
                      <path d="M2.5 6.2L5 8.7 9.5 3.6"></path>
                    </svg>
                  </span>
                ` : ''}
              </div>
            </div>
          `)}
        </div>
      ` : ''}

      ${this.providerLoading_ ? html`
        <div class="wall-status">
          ${this.providerItems_.length > 0 ? '正在加载更多…' : '正在加载壁纸…'}
        </div>
      ` : ''}
      ${this.showProviderEmpty_() ? html`
        <div class="wall-empty">暂无匹配的壁纸</div>
      ` : ''}
      ${this.showLoadMore_() ? html`
        <div id="providerSentinel" class="wall-sentinel"
            aria-hidden="true"></div>
      ` : ''}
    `}
  </div>
`}
<!--_html_template_end_-->`;
}
