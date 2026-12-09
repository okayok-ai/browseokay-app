// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySitesGridElement} from './browseokay_sites_grid.js';

export function getHtml(this: BrowseokaySitesGridElement) {
  return html`<!--_html_template_start_-->
<div class="bo-sites-stage" @wheel="${this.onStageWheel_}">
  <div class="bo-sites-grid ${this.editMode_ ? 'edit-mode' : ''}"
      style="${this.getGridStyle_()}">
    ${this.getRenderedCells_().map(cell => html`
      <div class="bo-tile ${this.editMode_ && this.editingIndex_ === cell.globalIdx ? 'editing-active' : ''}"
          role="button" tabindex="0" title="${cell.site.title}"
          data-index="${cell.globalIdx}"
          @click="${this.onTileClick_}"
          @contextmenu="${this.onTileContextmenu_}">
        <button type="button" class="bo-edit-remove" aria-label="删除网站"
            data-index="${cell.globalIdx}"
            @click="${this.onRemoveBtnClick_}">
          <svg width="10" height="10" viewBox="0 0 24 24" fill="none"
              stroke="currentColor" stroke-width="2.6" stroke-linecap="round">
            <line x1="18" y1="6" x2="6" y2="18"></line>
            <line x1="6" y1="6" x2="18" y2="18"></line>
          </svg>
        </button>
        <div class="bo-icon ${cell.extraClass}" style="${cell.inlineStyle}">
          ${cell.mode === 'custom' && cell.customIconSrc ? html`
            <img class="bo-custom-img" src="${cell.customIconSrc}"
                alt="${cell.site.title}">
          ` : html`
            ${cell.mode === 'solid' ? html`
              <span class="bo-solid-text"
                  style="font-size:${cell.site.iconFontSize || 20}px;">
                ${cell.glyph}
              </span>
            ` : html`
              ${cell.mode === 'mono' ? html`
                <span class="bo-mono-text">${cell.glyph.slice(0, 1)}</span>
              ` : html`
                ${cell.preset ? html`
                  <span class="bo-svg-wrap">${cell.preset.renderSvg()}</span>
                ` : html`
                  ${cell.showFavicon ? html`
                    <img class="bo-favicon-img" src="${cell.favUrl}"
                        alt="${cell.site.title}"
                        data-url="${cell.site.url}"
                        @error="${this.onFaviconImgError_}">
                  ` : html`
                    <span class="bo-mono-text">${cell.glyph.slice(0, 1)}</span>
                  `}
                `}
              `}
            `}
          `}
        </div>
        ${!this.config.hideIconLabel ? html`
          <div class="bo-label">${cell.site.title}</div>
        ` : ''}
      </div>
    `)}

    ${this.getGridInfo_().showAddTile ? html`
      <div class="bo-tile bo-add-tile" role="button" tabindex="0" title="添加网站"
          @click="${this.onAddTileClick_}">
        <div class="bo-icon add-tile-icon ${!this.config.iconShadow ? 'no-shadow' : ''}">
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

  ${this.getGridInfo_().totalPages > 1 ? html`
    <div class="bo-pagination">
      ${this.getPageIndices_().map(p => html`
        <button type="button"
            class="bo-page-dot ${p === this.getGridInfo_().safePage ? 'active' : ''}"
            aria-label="第 ${p + 1} 页"
            data-page="${p}"
            @click="${this.onPageDotClick_}"></button>
      `)}
    </div>
  ` : ''}
</div>
<!--_html_template_end_-->`;
}
