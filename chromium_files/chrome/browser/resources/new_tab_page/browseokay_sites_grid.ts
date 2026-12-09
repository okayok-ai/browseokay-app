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
      currentPage_: {type: Number},
      editMode_: {type: Boolean},
      editingIndex_: {type: Number},
      failedUrls_: {type: Array},
    };
  }

  accessor sites: BrowseokaySite[] = DEFAULT_BO_SITES;
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;
  accessor hasWallpaper: boolean = false;
  accessor isDark: boolean = false;

  protected accessor currentPage_: number = 0;
  protected accessor editMode_: boolean = false;
  protected accessor editingIndex_: number = -1;
  protected accessor failedUrls_: string[] = [];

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
    const start = safePage * pageSize;
    const end = start + pageSize;
    const visibleSites =
        this.sites.slice(start, Math.min(end, this.sites.length));
    const showAddTile = end > this.sites.length;
    return {
      rows: dims.rows,
      cols: dims.cols,
      start,
      safePage,
      totalPages,
      visibleSites,
      showAddTile,
    };
  }

  protected getRenderedCells_(): RenderedSiteCell[] {
    const info = this.getGridInfo_();
    return info.visibleSites.map((site, localIdx) => {
      const globalIdx = info.start + localIdx;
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
      };
    });
  }

  protected getPageIndices_(): number[] {
    const info = this.getGridInfo_();
    return Array.from({length: info.totalPages}, (_, i) => i);
  }

  protected getGridStyle_(): string {
    const dims = getLayoutDims(this.config);
    let gapX = '18px';
    let gapY = '24px';
    if (this.config.iconDensity === 'compact') {
      gapX = '12px';
      gapY = '16px';
    } else if (this.config.iconDensity === 'relaxed') {
      gapX = '26px';
      gapY = '30px';
    }
    return [
      `grid-template-columns: repeat(${dims.cols}, minmax(0, 1fr))`,
      `--bo-icon-size: ${this.config.iconSize}px`,
      `--bo-icon-radius: ${this.config.iconRadius}%`,
      `--bo-icon-opacity: ${(this.config.iconOpacity / 100).toFixed(2)}`,
      `gap: ${gapY} ${gapX}`,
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

    if (!this.config.iconShadow) {
      extraClass += ' no-shadow';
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
    this.currentPage_ =
        Number((e.currentTarget as HTMLElement).dataset['page']) || 0;
  }

  protected onStageWheel_(e: WheelEvent) {
    const info = this.getGridInfo_();
    if (info.totalPages <= 1) {
      return;
    }
    if (Math.abs(e.deltaX) > Math.abs(e.deltaY) && Math.abs(e.deltaX) > 24) {
      e.preventDefault();
      if (e.deltaX > 0 && info.safePage < info.totalPages - 1) {
        this.currentPage_ = info.safePage + 1;
      } else if (e.deltaX < 0 && info.safePage > 0) {
        this.currentPage_ = info.safePage - 1;
      }
    }
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-sites-grid': BrowseokaySitesGridElement;
  }
}

customElements.define(
    BrowseokaySitesGridElement.is, BrowseokaySitesGridElement);
