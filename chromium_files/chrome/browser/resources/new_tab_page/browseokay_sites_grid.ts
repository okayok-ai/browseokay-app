// Copyright 2026 Okayok AI

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayNtpConfig, BrowseokaySite, BrandPreset} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, DEFAULT_BO_SITES, favicon2Url, getLayoutDims, getSiteGlyphText, normalizeSiteUrl, resolveBrandPreset, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_sites_grid.css.js';
import {getHtml} from './browseokay_sites_grid.html.js';

export interface RenderedSiteCell {
  globalIdx: number;
  site: BrowseokaySite;
  mode: string;
  preset: BrandPreset|null;
  extraClass: string;
  inlineStyle: string;
  favUrl: string;
  customIconSrc: string;
  glyph: string;
  showFavicon: boolean;
  isActivePage: boolean;
}

export interface RenderedPage {
  pageIndex: number;
  cells: RenderedSiteCell[];
  showAddTile: boolean;
}

export class BrowseokaySitesGridElement extends CrLitElement {
  static get is() {
    return 'browseokay-sites-grid';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      sites: {type: Array},
      config: {type: Object},
      hasWallpaper: {type: Boolean, reflect: true},
      isDark: {type: Boolean, reflect: true},
      // Bare label text over a light wallpaper (tone + dim) uses ink.
      inkForeground: {type: Boolean, reflect: true},
      // Pin the pagination dots to the bottom of the viewport.
      anchorPagination: {type: Boolean, reflect: true},
      currentPage_: {type: Number},
      editMode_: {type: Boolean},
      editingIndex_: {type: Number},
      draggingIndex_: {type: Number},
      dragOverIndex_: {type: Number},
      failedUrls_: {type: Array},
      fadeTrigger_: {type: Boolean},
    };
  }

  accessor sites: BrowseokaySite[] = DEFAULT_BO_SITES;
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;
  accessor hasWallpaper: boolean = false;
  accessor isDark: boolean = false;
  accessor inkForeground: boolean = false;
  accessor anchorPagination: boolean = false;

  private accessor currentPage_: number = 0;
  protected accessor editMode_: boolean = false;
  protected accessor editingIndex_: number = -1;
  protected accessor draggingIndex_: number = -1;
  protected accessor dragOverIndex_: number = -1;
  private accessor failedUrls_: string[] = [];
  protected accessor fadeTrigger_: boolean = false;

  private wheelAccum_: number = 0;
  private wheelLastTs_: number = 0;
  private wheelLockedUntil_: number = 0;

  exitEditMode() {
    this.editMode_ = false;
    this.editingIndex_ = -1;
  }

  protected getGridInfo_() {
    const dims = getLayoutDims(this.config);
    const pageSize = dims.rows * dims.cols;
    const totalSlots = this.sites.length + 1;
    const totalPages = Math.max(1, Math.ceil(totalSlots / pageSize));
    const safePage = Math.min(this.currentPage_, totalPages - 1);
    return {
      rows: dims.rows,
      cols: dims.cols,
      safePage,
      totalPages,
    };
  }

  protected getRenderedPages_(): RenderedPage[] {
    const dims = getLayoutDims(this.config);
    const pageSize = dims.rows * dims.cols;
    const totalSlots = this.sites.length + 1;
    const totalPages = Math.max(1, Math.ceil(totalSlots / pageSize));
    const safePage = Math.min(this.currentPage_, totalPages - 1);
    const pages: RenderedPage[] = [];

    for (let pageIndex = 0; pageIndex < totalPages; pageIndex++) {
      const start = pageIndex * pageSize;
      const end = Math.min(start + pageSize, this.sites.length);
      const isActivePage = pageIndex === safePage;
      const cells: RenderedSiteCell[] =
          this.sites.slice(start, end).map((site, localIdx) => {
            const globalIdx = start + localIdx;
            const box = this.getIconBoxInfo_(site);
            return {
              globalIdx,
              site,
              mode: box.mode,
              preset: box.preset,
              extraClass: box.extraClass,
              inlineStyle: box.inlineStyle,
              favUrl: favicon2Url(site.url),
              customIconSrc: toWebUiImageUrl(site.customIconUrl),
              glyph: getSiteGlyphText(site),
              showFavicon: !this.failedUrls_.includes(site.url),
              isActivePage,
            };
          });
      pages.push({
        pageIndex,
        cells,
        showAddTile: pageIndex === totalPages - 1,
      });
    }
    return pages;
  }

  protected getTrackStyle_(): string {
    const info = this.getGridInfo_();
    return `transform: translate3d(-${info.safePage * 100}%, 0, 0);`;
  }

  protected getHostStyle_(): string {
    const iconOpacity = Math.min(100, Math.max(30, this.config.iconOpacity ?? 100)) / 100;
    const labelSize = Math.min(20, Math.max(10, this.config.labelSize || 12));
    const dims = getLayoutDims(this.config);
    const iconSize = this.config.iconSize || 64;
    const cellTarget = Math.max(132, iconSize + 72);
    const gridWidth = Math.min(1140, dims.cols * cellTarget);
    const parts = [
      `--bo-grid-width: ${gridWidth}px`,
      `--bo-icon-opacity: ${iconOpacity.toFixed(2)}`,
      `--bo-label-size: ${labelSize}px`,
      `--bo-label-line-height: ${labelSize + 4}px`,
    ];
    if (this.config.labelColor) {
      parts.push(`--bo-label-color: ${this.config.labelColor}`);
    }
    return parts.join('; ');
  }

  protected getPageIndices_(): number[] {
    const info = this.getGridInfo_();
    return Array.from({length: info.totalPages}, (_, i) => i);
  }

  protected getGridStyle_(): string {
    const dims = getLayoutDims(this.config);
    const iconSize = this.config.iconSize || 64;
    const labelSize = Math.min(20, Math.max(10, this.config.labelSize || 12));
    const cellTarget = Math.max(132, iconSize + 72);
    const gridMaxWidth = Math.min(1140, dims.cols * cellTarget);
    const rowHeight =
        iconSize + (this.config.hideIconLabel ? 10 : 19 + labelSize + 4);
    const gapY = 28;
    const gridHeight = dims.rows * rowHeight + Math.max(0, dims.rows - 1) * gapY;
    const gapX = 'clamp(16px, 2.4vw, 40px)';
    return [
      `grid-template-columns: repeat(${dims.cols}, minmax(0, 1fr))`,
      `grid-template-rows: repeat(${dims.rows}, ${rowHeight}px)`,
      `--bo-icon-size: ${iconSize}px`,
      `--bo-icon-radius: ${this.config.iconRadius}%`,
      `max-width: ${gridMaxWidth}px`,
      `min-height: ${gridHeight}px`,
      'width: 100%',
      `gap: ${gapY}px ${gapX}`,
    ].join('; ');
  }

  private getIconBoxInfo_(site: BrowseokaySite) {
    const mode = site.iconMode || 'default';
    const preset = resolveBrandPreset(site);
    const style = this.config.iconStyle || 'original';
    let bg = '';
    let fg = '#fff';
    let extraClass = '';

    if (mode === 'custom' && site.customIconUrl) {
      extraClass = 'mode-custom';
    } else if (mode === 'solid') {
      bg = site.solidColor || '#14b8a6';
      extraClass = 'mode-solid';
    } else if (mode === 'mono') {
      bg = '#18181b';
      fg = '#fff';
      extraClass = 'mode-brand';
    } else if (preset) {
      bg = preset.bg;
      fg = preset.fg;
      extraClass = 'mode-brand';
    } else {
      bg = this.isDark || this.hasWallpaper
          ? 'rgba(36, 38, 44, 0.86)'
          : 'rgba(255, 255, 255, 0.92)';
      fg = this.isDark || this.hasWallpaper ? '#fff' : '#18181b';
      extraClass = 'mode-brand';
    }

    if (style === 'dark') {
      extraClass += ' style-dark';
      if (preset) {
        fg = preset.darkFg || '#fff';
      }
    } else if (style === 'tinted') {
      extraClass += ' style-tinted';
    }

    const inlineStyle = (style === 'original' && bg)
        ? `background: ${bg}; color: ${fg};`
        : (style === 'dark' ? `color: ${fg};` : '');

    return {mode, preset, extraClass, inlineStyle};
  }

  protected onFaviconImgError_(e: Event) {
    const url = (e.currentTarget as HTMLElement).dataset['url'] || '';
    if (url && !this.failedUrls_.includes(url)) {
      this.failedUrls_ = [...this.failedUrls_, url];
    }
  }

  protected onTileClick_(e: Event) {
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    const site = this.sites[index];
    if (!site) {
      return;
    }
    if (this.editMode_) {
      e.preventDefault();
      this.editingIndex_ = index;
      this.fire('bo-edit-site', {index});
      return;
    }
    const target = normalizeSiteUrl(site.url);
    if (!target) {
      return;
    }
    if (this.config.openSiteNewTab) {
      window.open(target, '_blank', 'noopener');
    } else {
      window.location.href = target;
    }
  }

  protected onTileContextmenu_(e: MouseEvent) {
    e.preventDefault();
    e.stopPropagation();
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    this.editMode_ = true;
    this.editingIndex_ = index;
    this.fire('bo-edit-site', {index});
  }

  protected onTileDragstart_(e: DragEvent) {
    const idx = Number((e.currentTarget as HTMLElement).dataset['index']);
    if (Number.isNaN(idx)) {
      return;
    }
    this.draggingIndex_ = idx;
    if (e.dataTransfer) {
      e.dataTransfer.effectAllowed = 'move';
      e.dataTransfer.setData('text/plain', String(idx));
    }
  }

  protected onTileDragover_(e: DragEvent) {
    e.preventDefault();
    if (e.dataTransfer) {
      e.dataTransfer.dropEffect = 'move';
    }
    const idx = Number((e.currentTarget as HTMLElement).dataset['index']);
    if (!Number.isNaN(idx) && idx !== this.draggingIndex_) {
      this.dragOverIndex_ = idx;
    }
  }

  protected onTileDragleave_(e: DragEvent) {
    const idx = Number((e.currentTarget as HTMLElement).dataset['index']);
    if (this.dragOverIndex_ === idx) {
      this.dragOverIndex_ = -1;
    }
  }

  protected onTileDrop_(e: DragEvent) {
    e.preventDefault();
    e.stopPropagation();
    const toIndex = Number((e.currentTarget as HTMLElement).dataset['index']);
    const rawFrom = e.dataTransfer?.getData('text/plain');
    const fromIndex = this.draggingIndex_ >= 0
        ? this.draggingIndex_
        : (rawFrom ? Number(rawFrom) : -1);
    this.draggingIndex_ = -1;
    this.dragOverIndex_ = -1;
    if (fromIndex >= 0 && toIndex >= 0 && fromIndex !== toIndex &&
        fromIndex < this.sites.length && toIndex < this.sites.length) {
      this.fire('bo-reorder-sites', {fromIndex, toIndex});
    }
  }

  protected onTileDragend_() {
    this.draggingIndex_ = -1;
    this.dragOverIndex_ = -1;
  }

  protected onRemoveBtnClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    this.fire('bo-remove-site', {index});
  }

  protected onAddTileClick_(e: Event) {
    e.stopPropagation();
    this.fire('bo-add-site');
  }

  protected onPageDotClick_(e: Event) {
    const target = Number((e.currentTarget as HTMLElement).dataset['page']) || 0;
    this.setPage_(target);
  }

  protected onPrevPageClick_() {
    const info = this.getGridInfo_();
    this.setPage_(Math.max(0, info.safePage - 1));
  }

  protected onNextPageClick_() {
    const info = this.getGridInfo_();
    this.setPage_(Math.min(info.totalPages - 1, info.safePage + 1));
  }

  private setPage_(nextPage: number) {
    if (nextPage === this.currentPage_) {
      return;
    }
    if (this.config.pageAnimation === 'fade') {
      this.fadeTrigger_ = false;
      requestAnimationFrame(() => {
        this.currentPage_ = nextPage;
        this.fadeTrigger_ = true;
      });
    } else {
      this.currentPage_ = nextPage;
    }
  }

  handleWheelNavigation(e: WheelEvent): boolean {
    const info = this.getGridInfo_();
    if (info.totalPages <= 1 || e.ctrlKey) {
      return false;
    }
    const useX = Math.abs(e.deltaX) >= Math.abs(e.deltaY);
    const delta = useX ? e.deltaX : e.deltaY;
    if (Math.abs(delta) < 2) {
      return false;
    }

    e.preventDefault();
    const now = Date.now();
    if (now < this.wheelLockedUntil_) {
      return true;
    }
    if (now - this.wheelLastTs_ > 180) {
      this.wheelAccum_ = 0;
    }
    this.wheelAccum_ += delta;
    this.wheelLastTs_ = now;

    const threshold = useX ? 36 : 40;
    if (Math.abs(this.wheelAccum_) >= threshold) {
      const dir = this.wheelAccum_ > 0 ? 1 : -1;
      this.wheelAccum_ = 0;
      this.wheelLockedUntil_ = now + 380;
      const nextPage =
          Math.min(info.totalPages - 1, Math.max(0, info.safePage + dir));
      if (nextPage !== info.safePage) {
        this.setPage_(nextPage);
      }
    }
    return true;
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-sites-grid': BrowseokaySitesGridElement;
  }
}

customElements.define(
    BrowseokaySitesGridElement.is, BrowseokaySitesGridElement);
