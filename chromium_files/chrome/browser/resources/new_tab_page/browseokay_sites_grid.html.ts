// Copyright 2026 Okayok AI

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySitesGridElement} from './browseokay_sites_grid.js';

export function getHtml(this: BrowseokaySitesGridElement) {
  return html`<!--_html_template_start_-->
<div class="bo-sites-stage ${this.config.iconShadow === false ? 'no-icon-shadow' : ''} ${this.config.labelShadow === false ? 'no-label-shadow' : ''}"
    style="${this.getHostStyle_()}">
  <div class="bo-viewport-row">
    ${this.config.showPageArrows && this.getGridInfo_().totalPages > 1 ? html`
      <button type="button" class="bo-page-arrow prev" aria-label="上一页"
          ?disabled="${this.getGridInfo_().safePage <= 0}"
          @click="${this.onPrevPageClick_}">
        <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
            stroke="currentColor" stroke-width="2" stroke-linecap="round"
            stroke-linejoin="round">
          <polyline points="15 18 9 12 15 6"></polyline>
        </svg>
      </button>
    ` : ''}
    <div class="bo-pages-viewport">
      <div class="bo-pages-track ${this.isDraggingTrack_ ? 'dragging-track' : ''} ${this.fadeTrigger_ ? 'fade-active' : ''}"
          data-animation="${this.config.pageAnimation || 'slide'}"
          style="${this.getTrackStyle_()}">
      ${this.getRenderedPages_().map(page => html`
        <div class="bo-page-slide"
            aria-hidden="${page.pageIndex !== this.getGridInfo_().safePage ? 'true' : 'false'}"
            ?inert="${page.pageIndex !== this.getGridInfo_().safePage}">
          <div class="bo-sites-grid ${this.editMode_ ? 'edit-mode' : ''}"
              style="${this.getGridStyle_()}">
            ${page.cells.map(item => html`
              <div class="bo-tile ${this.editMode_ && this.editingIndex_ === item.globalIdx ? 'editing-active' : ''} ${this.draggingIndex_ === item.globalIdx ? 'dragging' : ''} ${this.dragOverIndex_ === item.globalIdx && this.dragMode_ === 'merge' ? 'drag-merge' : ''} ${this.dragOverIndex_ === item.globalIdx && this.dragMode_ === 'before' ? 'drag-before' : ''} ${this.dragOverIndex_ === item.globalIdx && this.dragMode_ === 'after' ? 'drag-after' : ''}"
                  role="button" tabindex="${item.isActivePage ? '0' : '-1'}"
                  title="${item.site.title}"
                  draggable="true"
                  data-index="${item.globalIdx}"
                  @click="${this.onTileClick_}"
                  @contextmenu="${this.onTileContextmenu_}"
                  @dragstart="${this.onTileDragstart_}"
                  @dragover="${this.onTileDragover_}"
                  @dragleave="${this.onTileDragleave_}"
                  @drop="${this.onTileDrop_}"
                  @dragend="${this.onTileDragend_}">
                <button type="button" class="bo-edit-remove"
                    aria-label="${item.isFolder ? '解散分组' : '删除网站'}"
                    title="${item.isFolder ? '解散分组' : '删除网站'}"
                    tabindex="${item.isActivePage ? '0' : '-1'}"
                    data-index="${item.globalIdx}"
                    @click="${this.onRemoveBtnClick_}">
                  <svg width="10" height="10" viewBox="0 0 24 24" fill="none"
                      stroke="currentColor" stroke-width="2.6" stroke-linecap="round">
                    <line x1="18" y1="6" x2="6" y2="18"></line>
                    <line x1="6" y1="6" x2="18" y2="18"></line>
                  </svg>
                </button>
                ${item.isFolder ? html`
                  <div class="bo-icon bo-folder-icon">
                    <div class="bo-folder-mini-grid">
                      ${item.folderPreviews.map(child => html`
                        <div class="bo-mini-icon ${child.extraClass}"
                            style="${child.inlineStyle}">
                          ${child.mode === 'custom' && child.customIconSrc ? html`
                            <img class="bo-mini-custom-img"
                                src="${child.customIconSrc}" alt="">
                          ` : html`
                            ${child.mode === 'solid' ? html`
                              <span class="bo-mini-glyph">
                                ${child.glyph.slice(0, 1)}
                              </span>
                            ` : html`
                              ${child.mode === 'mono' ? html`
                                <span class="bo-mini-glyph">
                                  ${child.glyph.slice(0, 1)}
                                </span>
                              ` : html`
                                ${child.preset ? html`
                                  <span class="bo-mini-svg-wrap">
                                    ${child.preset.renderSvg()}
                                  </span>
                                ` : html`
                                  ${child.showFavicon ? html`
                                    <img class="bo-mini-fav-img"
                                        src="${child.favUrl}" alt=""
                                        data-fail-key="${child.failKey}"
                                        @error="${this.onFaviconImgError_}">
                                  ` : html`
                                    <span class="bo-mini-glyph">
                                      ${child.glyph.slice(0, 1)}
                                    </span>
                                  `}
                                `}
                              `}
                            `}
                          `}
                        </div>
                      `)}
                    </div>
                  </div>
                ` : html`
                  <div class="bo-icon ${item.extraClass}" style="${item.inlineStyle}">
                    ${item.mode === 'custom' && item.customIconSrc ? html`
                      <img class="bo-custom-img" src="${item.customIconSrc}"
                          alt="${item.site.title}">
                    ` : html`
                      ${item.mode === 'solid' ? html`
                        <span class="bo-solid-text"
                            style="${this.getSolidTextStyle_(item.site, item.glyph)}">
                          ${item.glyph}
                        </span>
                      ` : html`
                        ${item.mode === 'mono' ? html`
                          <span class="bo-mono-text">${item.glyph.slice(0, 1)}</span>
                        ` : html`
                          ${item.preset ? html`
                            <span class="bo-svg-wrap">${item.preset.renderSvg()}</span>
                          ` : html`
                            ${item.showFavicon ? html`
                              <img class="bo-favicon-img" src="${item.favUrl}"
                                  alt="${item.site.title}"
                                  data-fail-key="${item.failKey}"
                                  @error="${this.onFaviconImgError_}">
                            ` : html`
                              <span class="bo-mono-text">${item.glyph.slice(0, 1)}</span>
                            `}
                          `}
                        `}
                      `}
                    `}
                  </div>
                `}
                ${!this.config.hideIconLabel ? html`
                  <div class="bo-label">${item.site.title}</div>
                ` : ''}
              </div>
            `)}
            ${page.showAddTile ? html`
              <div class="bo-tile bo-add-tile" role="button"
                  tabindex="${page.pageIndex === this.getGridInfo_().safePage ? '0' : '-1'}"
                  title="添加网站"
                  @click="${this.onAddTileClick_}">
                <div class="bo-icon add-tile-icon">
                  <svg width="20" height="20" viewBox="0 0 24 24" fill="none"
                      stroke="currentColor" stroke-width="2.1" stroke-linecap="round">
                    <line x1="12" y1="5" x2="12" y2="19"></line>
                    <line x1="5" y1="12" x2="19" y2="12"></line>
                  </svg>
                </div>
                ${!this.config.hideIconLabel ? html`
                  <div class="bo-label">添加网站</div>
                ` : ''}
              </div>
            ` : ''}
          </div>
        </div>
      `)}
      </div>
    </div>
    ${this.config.showPageArrows && this.getGridInfo_().totalPages > 1 ? html`
      <button type="button" class="bo-page-arrow next" aria-label="下一页"
          ?disabled="${this.getGridInfo_().safePage >= this.getGridInfo_().totalPages - 1}"
          @click="${this.onNextPageClick_}">
        <svg width="16" height="16" viewBox="0 0 24 24" fill="none"
            stroke="currentColor" stroke-width="2" stroke-linecap="round"
            stroke-linejoin="round">
          <polyline points="9 18 15 12 9 6"></polyline>
        </svg>
      </button>
    ` : ''}
  </div>

  ${this.getGridInfo_().totalPages > 1 ? html`
    <div class="bo-pagination">
      ${this.getPageIndices_().map(item => html`
        <button type="button"
            class="bo-page-dot ${item === this.getGridInfo_().safePage ? 'active' : ''}"
            aria-label="第 ${item + 1} 页"
            data-page="${item}"
            @click="${this.onPageDotClick_}"></button>
      `)}
    </div>
  ` : ''}

  ${this.getOpenFolder_() ? html`
    <div class="bo-folder-backdrop ${this.draggingChildIndex_ >= 0 ? 'extract-hint' : ''}"
        @click="${this.onFolderBackdropClick_}"
        @dragover="${this.onFolderBackdropDragover_}"
        @drop="${this.onFolderBackdropDrop_}">
      <div class="bo-folder-shell" @click="${this.onFolderShellClick_}">
        <input class="bo-folder-title-input" type="text" maxlength="24"
            aria-label="分组名称"
            .value="${this.folderTitleDraft_}"
            @input="${this.onFolderTitleInput_}"
            @blur="${this.onFolderTitleBlur_}"
            @keydown="${this.onFolderTitleKeydown_}">
        <div class="bo-folder-dialog"
            @dragover="${this.onFolderDialogDragover_}"
            @drop="${this.onFolderDialogDrop_}">
          <div class="bo-folder-grid">
            ${this.getOpenFolderCells_().map((item, index) => html`
              <div class="bo-folder-child-tile ${this.draggingChildIndex_ === index ? 'dragging' : ''} ${this.dragOverChildIndex_ === index ? 'drag-over' : ''}"
                  role="button" tabindex="0"
                  title="${item.site.title}"
                  draggable="true"
                  data-child-index="${index}"
                  @click="${this.onChildTileClick_}"
                  @contextmenu="${this.onChildTileContextmenu_}"
                  @dragstart="${this.onChildTileDragstart_}"
                  @dragover="${this.onChildTileDragover_}"
                  @drop="${this.onChildTileDrop_}"
                  @dragend="${this.onChildTileDragend_}">
                <button type="button" class="bo-child-extract-btn"
                    title="移出分组" aria-label="移出分组"
                    data-child-index="${index}"
                    @click="${this.onChildExtractClick_}">
                  <svg width="10" height="10" viewBox="0 0 24 24" fill="none"
                      stroke="currentColor" stroke-width="2.4" stroke-linecap="round"
                      stroke-linejoin="round">
                    <polyline points="7 17 17 7"></polyline>
                    <polyline points="7 7 17 7 17 17"></polyline>
                  </svg>
                </button>
                <div class="bo-folder-child-icon ${item.extraClass}"
                    style="${item.inlineStyle}">
                  ${item.mode === 'custom' && item.customIconSrc ? html`
                    <img class="bo-custom-img" src="${item.customIconSrc}"
                        alt="${item.site.title}">
                  ` : html`
                    ${item.mode === 'solid' ? html`
                      <span class="bo-solid-text"
                          style="${this.getSolidTextStyle_(item.site, item.glyph)}">
                        ${item.glyph}
                      </span>
                    ` : html`
                      ${item.mode === 'mono' ? html`
                        <span class="bo-mono-text">${item.glyph.slice(0, 1)}</span>
                      ` : html`
                        ${item.preset ? html`
                          <span class="bo-svg-wrap">${item.preset.renderSvg()}</span>
                        ` : html`
                          ${item.showFavicon ? html`
                            <img class="bo-favicon-img" src="${item.favUrl}"
                                alt="${item.site.title}"
                                data-fail-key="${item.failKey}"
                                @error="${this.onFaviconImgError_}">
                          ` : html`
                            <span class="bo-mono-text">${item.glyph.slice(0, 1)}</span>
                          `}
                        `}
                      `}
                    `}
                  `}
                </div>
                <div class="bo-folder-child-label">${item.site.title}</div>
              </div>
            `)}
          </div>
          <div class="bo-folder-footer">
            <span class="bo-folder-tip">拖拽图标到外部可移出 · 右键图标可编辑</span>
            <button type="button" class="bo-folder-dissolve-btn"
                @click="${this.onFolderDissolveClick_}">解散分组</button>
          </div>
        </div>
      </div>
    </div>
  ` : ''}
</div>
<!--_html_template_end_-->`;
}
