// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayWallpaperPageElement} from './browseokay_wallpaper_page.js';

export function getHtml(this: BrowseokayWallpaperPageElement) {
  return html`<!--_html_template_start_-->
<input id="wallpaperFileInput" type="file" accept="image/*" hidden
    @change="${this.onFileInputChange_}">

${this.viewMode_ === 'main' ? html`
  <section class="bo-card">
    <sp-heading class="bo-card-head"
        @back-button-click="${this.onHeadingBackButtonClick_}"
        back-button-aria-label="$i18n{backButton}">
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
        <span>上传图片</span>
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

    <div class="bo-toggle-row">
      <span class="bo-toggle-label">每日自动换图</span>
      <cr-toggle ?checked="${this.dailyWallpaper}"
          @change="${this.onDailyToggleChange_}"></cr-toggle>
    </div>
    <div class="bo-toggle-row">
      <span class="bo-toggle-label">右下角换图按钮</span>
      <cr-toggle ?checked="${this.config.showRandomFab}"
          @change="${this.onShowRandomFabChange_}"></cr-toggle>
    </div>
  </section>

  ${this.wallpaper ? html`
    <section class="bo-card">
      <div class="bo-group-title">画面调校</div>
      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">压暗遮罩</span>
          <span class="bo-slider-val">${this.dim}%</span>
        </div>
        <input class="bo-range" type="range" min="0" max="70" step="2"
            style="${this.rangeStyle_(this.dim, 0, 70)}"
            .value="${String(this.dim)}" @input="${this.onDimInput_}">
      </div>
      <div class="bo-slider-item">
        <div class="bo-slider-head">
          <span class="bo-slider-title">背景模糊</span>
          <span class="bo-slider-val">${this.blurPx}px</span>
        </div>
        <input class="bo-range" type="range" min="0" max="20" step="1"
            style="${this.rangeStyle_(this.blurPx, 0, 20)}"
            .value="${String(this.blurPx)}" @input="${this.onBlurInput_}">
      </div>
    </section>
  ` : ''}

  <section class="bo-card">
    <div class="bo-group-title">精选合集</div>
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
        back-button-aria-label="$i18n{backButton}">
      <h2 slot="heading">壁纸库</h2>
    </sp-heading>

    <div class="bo-seg bo-seg-2">
      <button type="button"
          class="bo-seg-btn ${this.galleryTab_ === 'pick' ? 'active' : ''}"
          data-tab="pick" @click="${this.onGalleryTabClick_}">挑选壁纸</button>
      <button type="button"
          class="bo-seg-btn ${this.galleryTab_ === 'sources' ? 'active' : ''}"
          data-tab="sources" @click="${this.onGalleryTabClick_}">壁纸源</button>
    </div>

    ${this.galleryTab_ === 'pick' ? html`
      <div class="wall-pill-row">
        <button type="button"
            class="wall-pill ${this.pickSubTab_ === 'cloud' ? 'active' : ''}"
            data-sub="cloud" @click="${this.onPickSubTabClick_}">云端</button>
        <button type="button"
            class="wall-pill ${this.pickSubTab_ === 'gradients' ? 'active' : ''}"
            data-sub="gradients" @click="${this.onPickSubTabClick_}">纯色与渐变</button>
        <button type="button"
            class="wall-pill ${this.pickSubTab_ === 'local' ? 'active' : ''}"
            data-sub="local" @click="${this.onPickSubTabClick_}">本地</button>
        <button type="button"
            class="wall-pill ${this.pickSubTab_ === 'library' ? 'active' : ''}"
            data-sub="library" @click="${this.onPickSubTabClick_}">收藏与最近</button>
      </div>

      ${this.pickSubTab_ === 'cloud' ? html`
        <form class="wall-search-form" @submit="${this.onSearchSubmit_}">
          <input class="wall-search-input" type="text"
              placeholder="搜索 Unsplash 或精选壁纸…"
              .value="${this.searchQuery_}"
              @input="${this.onSearchInput_}">
          <button type="submit" class="wall-search-submit"
              ?disabled="${this.busyAction_ === 'search'}">
            ${this.busyAction_ === 'search' ? '搜索中…' : '搜索'}
          </button>
        </form>

        <div class="wall-color-row">
          ${this.getColorFilters_().map(item => html`
            <button type="button"
                class="wall-color-dot ${this.selectedColor_ === item.id ? 'selected' : ''}"
                style="background:${item.hex};"
                title="${item.label}"
                data-color="${item.id}"
                @click="${this.onColorClick_}"></button>
          `)}
          ${this.selectedColor_ ? html`
            <button type="button" class="wall-clear-link"
                @click="${this.onClearColorClick_}">清除色系</button>
          ` : ''}
        </div>

        <div class="wall-tag-row">
          ${this.getTagFilters_().map(item => html`
            <button type="button"
                class="wall-tag-chip ${this.selectedTag_ === item.id && !this.selectedCollectionId_ ? 'active' : ''}"
                data-tag="${item.id}"
                @click="${this.onTagClick_}">
              ${item.label}
            </button>
          `)}
        </div>

        ${this.errorMessage_ ? html`
          <div class="wall-error">${this.errorMessage_}</div>
        ` : ''}

        ${this.busyAction_ === 'search' ? html`
          <div class="wall-status">正在加载壁纸…</div>
        ` : html`${this.getDisplayedCloudItems_().length === 0 ? html`
          <div class="wall-empty">暂无匹配的壁纸</div>
        ` : html`
          <div class="item-grid">
            ${this.getDisplayedCloudItems_().map(item => html`
              <div class="item-tile ${this.wallpaper?.id === item.id ? 'active' : ''}"
                  role="button" tabindex="0" data-id="${item.id}"
                  title="${item.title}" @click="${this.onItemClick_}">
                <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
                  <button type="button"
                      class="item-fav-btn ${this.isFavorite_(item.id) ? 'faved' : ''}"
                      data-id="${item.id}"
                      aria-label="收藏壁纸"
                      @click="${this.onToggleFavoriteClick_}">
                    <svg viewBox="0 0 16 16"
                        fill="${this.isFavorite_(item.id) ? 'currentColor' : 'none'}"
                        stroke="currentColor" stroke-width="1.5">
                      <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
                    </svg>
                  </button>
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
              </div>
            `)}
          </div>
        `}`}
      ` : ''}

      ${this.pickSubTab_ === 'gradients' ? html`
        <div class="item-grid">
          ${this.getGradientItems_().map(item => html`
            <div class="item-tile ${this.wallpaper?.id === item.id ? 'active' : ''}"
                role="button" tabindex="0" data-id="${item.id}"
                title="${item.title}" @click="${this.onItemClick_}">
              <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
                <button type="button"
                    class="item-fav-btn ${this.isFavorite_(item.id) ? 'faved' : ''}"
                    data-id="${item.id}"
                    aria-label="收藏壁纸"
                    @click="${this.onToggleFavoriteClick_}">
                  <svg viewBox="0 0 16 16"
                      fill="${this.isFavorite_(item.id) ? 'currentColor' : 'none'}"
                      stroke="currentColor" stroke-width="1.5">
                    <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
                  </svg>
                </button>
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
            </div>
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
          <div class="bo-notice">支持 JPG、PNG、WebP，图片仅保存在本地浏览器，不上传服务器。</div>
        `}
      ` : ''}

      ${this.pickSubTab_ === 'library' ? html`
        <div class="wall-lib-subhead">我的收藏</div>
        ${this.getFavoriteWallpapers_().length === 0 ? html`
          <div class="wall-empty">暂无收藏，悬停云端或渐变壁纸点心形即可收藏</div>
        ` : html`
          <div class="item-grid">
            ${this.getFavoriteWallpapers_().map(item => html`
              <div class="item-tile ${this.wallpaper?.id === item.id ? 'active' : ''}"
                  role="button" tabindex="0" data-id="${item.id}"
                  title="${item.title}" @click="${this.onItemClick_}">
                <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
                  <button type="button" class="item-fav-btn faved"
                      data-id="${item.id}"
                      aria-label="取消收藏"
                      @click="${this.onToggleFavoriteClick_}">
                    <svg viewBox="0 0 16 16" fill="currentColor"
                        stroke="currentColor" stroke-width="1.5">
                      <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
                    </svg>
                  </button>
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
              </div>
            `)}
          </div>
        `}

        <div class="wall-lib-subhead">最近使用</div>
        ${this.getRecentWallpapers_().length === 0 ? html`
          <div class="wall-empty">使用过的壁纸会出现在这里</div>
        ` : html`
          <div class="item-grid">
            ${this.getRecentWallpapers_().map(item => html`
              <div class="item-tile ${this.wallpaper?.id === item.id ? 'active' : ''}"
                  role="button" tabindex="0" data-id="${item.id}"
                  title="${item.title}" @click="${this.onItemClick_}">
                <div class="item-thumb" style="${this.getItemThumbStyle_(item)}">
                  <button type="button"
                      class="item-fav-btn ${this.isFavorite_(item.id) ? 'faved' : ''}"
                      data-id="${item.id}"
                      aria-label="收藏壁纸"
                      @click="${this.onToggleFavoriteClick_}">
                    <svg viewBox="0 0 16 16"
                        fill="${this.isFavorite_(item.id) ? 'currentColor' : 'none'}"
                        stroke="currentColor" stroke-width="1.5">
                      <path d="M8 13.5l-4.7-4.4a3 3 0 0 1 4.2-4.2L8 5.4l.5-.5a3 3 0 1 1 4.2 4.2L8 13.5z"></path>
                    </svg>
                  </button>
                </div>
                <div class="item-title">${item.title}</div>
              </div>
            `)}
          </div>
        `}
      ` : ''}
    ` : html`
      <div class="wall-source-list">
        ${this.getAvailableSources_().map(item => html`
          <button type="button"
              class="wall-source-card ${(this.config.wallpaperSource || 'all') === item.id ? 'active' : ''}"
              ?disabled="${!item.enabled}"
              data-source="${item.id}"
              @click="${this.onSourceClick_}">
            <div class="wall-source-meta">
              <span class="wall-source-title">
                ${item.name}${!item.enabled ? '（未配置）' : ''}
              </span>
              <span class="wall-source-desc">${item.description}</span>
            </div>
            ${(this.config.wallpaperSource || 'all') === item.id ? html`
              <span class="wall-source-check" aria-hidden="true">
                <svg viewBox="0 0 12 12" fill="none" stroke="currentColor"
                    stroke-width="2" stroke-linecap="round"
                    stroke-linejoin="round">
                  <path d="M2.5 6.2L5 8.7 9.5 3.6"></path>
                </svg>
              </span>
            ` : ''}
          </button>
        `)}
      </div>
      <div class="bo-hint">「随机一张」和「每日自动换图」将按所选壁纸源拉取高清横屏壁纸。</div>
    `}
  </section>
`}
<!--_html_template_end_-->`;
}
