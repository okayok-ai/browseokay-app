// Copyright 2026 Okayok AI

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayNtpConfig, BrowseokaySite, BrandPreset} from './browseokay_ntp_shared.js';
import {computeCanvasScale, DEFAULT_BO_CONFIG, DEFAULT_BO_SITES, favicon2Url, getSiteFallbackGradient, getSiteGlyphText, isSiteFolder, normalizeSiteUrl, resolveBrandPreset, resolveLobeIcon, resolveSimpleIcon, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_sites_grid.css.js';
import {getHtml} from './browseokay_sites_grid.html.js';

export interface RenderedChildPreview {
  globalChildIdx: number;
  site: BrowseokaySite;
  mode: string;
  preset: BrandPreset|null;
  extraClass: string;
  inlineStyle: string;
  favUrl: string;
  failKey: string;
  customIconSrc: string;
  glyph: string;
  showFavicon: boolean;
}

export interface RenderedSiteCell {
  globalIdx: number;
  site: BrowseokaySite;
  isFolder: boolean;
  folderPreviews: RenderedChildPreview[];
  mode: string;
  preset: BrandPreset|null;
  extraClass: string;
  inlineStyle: string;
  favUrl: string;
  failKey: string;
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

export interface PaginationDotItem {
  page: number;
  active: boolean;
  edge: boolean;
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
      // Elevate host stacking context above searchbox when a folder is open.
      folderOpen: {type: Boolean, reflect: true},
      currentPage_: {type: Number},
      editMode_: {type: Boolean},
      editingIndex_: {type: Number},
      editingChildIndex_: {type: Number},
      draggingIndex_: {type: Number},
      dragOverIndex_: {type: Number},
      failedUrls_: {type: Array},
      fadeTrigger_: {type: Boolean},
      dragOffsetPx_: {type: Number},
      isDraggingTrack_: {type: Boolean},
      openFolderIndex_: {type: Number},
      folderVisible_: {type: Boolean},
      folderPage_: {type: Number},
      folderTitleDraft_: {type: String},
      dragMode_: {type: String},
      childDragMode_: {type: String},
      draggingChildIndex_: {type: Number},
      dragOverChildIndex_: {type: Number},
      viewportW_: {type: Number},
      viewportH_: {type: Number},
      canvasW_: {type: Number},
      canvasH_: {type: Number},
    };
  }

  accessor sites: BrowseokaySite[] = DEFAULT_BO_SITES;
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;
  accessor hasWallpaper: boolean = false;
  accessor isDark: boolean = false;
  accessor inkForeground: boolean = false;
  accessor anchorPagination: boolean = false;
  accessor folderOpen: boolean = false;

  private accessor currentPage_: number = 0;
  protected accessor editMode_: boolean = false;
  protected accessor editingIndex_: number = -1;
  protected accessor editingChildIndex_: number = -1;
  protected accessor draggingIndex_: number = -1;
  protected accessor dragOverIndex_: number = -1;
  private accessor failedUrls_: string[] = [];
  protected accessor fadeTrigger_: boolean = false;
  private accessor dragOffsetPx_: number = 0;
  protected accessor isDraggingTrack_: boolean = false;
  private accessor openFolderIndex_: number = -1;
  protected accessor folderVisible_: boolean = false;
  private accessor folderPage_: number = 0;
  private folderClosing_: boolean = false;
  private folderCloseTimer_: number = 0;
  protected accessor folderTitleDraft_: string = '';
  protected accessor dragMode_: '' | 'merge' | 'before' | 'after' = '';
  protected accessor childDragMode_: '' | 'before' | 'after' = '';
  protected accessor draggingChildIndex_: number = -1;
  protected accessor dragOverChildIndex_: number = -1;
  private accessor viewportW_: number = 1280;
  private accessor viewportH_: number = 600;
  private accessor canvasW_: number = 1440;
  private accessor canvasH_: number = 900;
  private resizeObserver_: ResizeObserver|null = null;

  private wheelAccum_: number = 0;
  private wheelLastTs_: number = 0;
  private wheelLockedUntil_: number = 0;
  private wheelSnapDir_: number = 0;
  private wheelSettleTimer_: number = 0;
  private rawTrackDragPx_: number = 0;
  private lastWheelDx_: number = 0;

  private pointerActive_: boolean = false;
  private pointerId_: number = -1;
  private pointerStartX_: number = 0;
  private pointerStartY_: number = 0;
  private pointerLockedAxis_: '' | 'x' | 'y' = '';
  private pointerLastX_: number = 0;
  private pointerLastTs_: number = 0;
  private pointerVelocityX_: number = 0;

  private boundPointerDown_ = (e: PointerEvent) => this.onWindowPointerDown_(e);
  private boundPointerMove_ = (e: PointerEvent) => this.onWindowPointerMove_(e);
  private boundPointerUp_ = (e: PointerEvent) => this.onWindowPointerUp_(e);
  private boundKeyDown_ = (e: KeyboardEvent) => this.onWindowKeyDown_(e);
  private boundResize_ = () => this.measureViewport_();

  override connectedCallback() {
    super.connectedCallback();
    window.addEventListener('pointerdown', this.boundPointerDown_);
    window.addEventListener('pointermove', this.boundPointerMove_);
    window.addEventListener('pointerup', this.boundPointerUp_);
    window.addEventListener('pointercancel', this.boundPointerUp_);
    window.addEventListener('keydown', this.boundKeyDown_);
    window.addEventListener('resize', this.boundResize_);
    this.resizeObserver_ = new ResizeObserver(() => this.measureViewport_());
    this.resizeObserver_.observe(this);
    if (this.parentElement) {
      this.resizeObserver_.observe(this.parentElement);
    }
    requestAnimationFrame(() => this.measureViewport_());
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    window.removeEventListener('pointerdown', this.boundPointerDown_);
    window.removeEventListener('pointermove', this.boundPointerMove_);
    window.removeEventListener('pointerup', this.boundPointerUp_);
    window.removeEventListener('pointercancel', this.boundPointerUp_);
    window.removeEventListener('keydown', this.boundKeyDown_);
    window.removeEventListener('resize', this.boundResize_);
    if (this.resizeObserver_) {
      this.resizeObserver_.disconnect();
      this.resizeObserver_ = null;
    }
    if (this.wheelSettleTimer_) {
      window.clearTimeout(this.wheelSettleTimer_);
      this.wheelSettleTimer_ = 0;
    }
    if (this.folderCloseTimer_) {
      window.clearTimeout(this.folderCloseTimer_);
      this.folderCloseTimer_ = 0;
    }
  }

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    const open = this.openFolderIndex_ >= 0 && !!this.getOpenFolder_();
    if (!open && this.openFolderIndex_ >= 0) {
      if (this.folderCloseTimer_) {
        window.clearTimeout(this.folderCloseTimer_);
        this.folderCloseTimer_ = 0;
      }
      this.openFolderIndex_ = -1;
      this.folderVisible_ = false;
      this.folderClosing_ = false;
      this.folderPage_ = 0;
    }
    if (this.folderOpen !== open) {
      this.folderOpen = open;
    }
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    if (changedProperties.has('config') ||
        changedProperties.has('anchorPagination')) {
      requestAnimationFrame(() => this.measureViewport_());
    }
  }

  private measureViewport_() {
    const rect = this.getBoundingClientRect();
    const w = Math.max(320, Math.round(rect.width || window.innerWidth || 1280));
    const parent = this.parentElement;
    const hostStyle = getComputedStyle(this);
    const gridMarginTop = parseFloat(hostStyle.marginTop) || 0;
    const hostPadTop = parseFloat(hostStyle.paddingTop) || 0;
    const hostPadBottom = parseFloat(hostStyle.paddingBottom) || 0;
    let containerH = window.innerHeight || 800;
    let h: number;
    if (parent) {
      const pStyle = getComputedStyle(parent);
      const padTop = parseFloat(pStyle.paddingTop) || 0;
      const padBottom = parseFloat(pStyle.paddingBottom) || 0;
      containerH = parent.clientHeight || containerH;
      let aboveH = padTop + gridMarginTop + hostPadTop;
      for (const child of Array.from(parent.children)) {
        if (child === this) {
          break;
        }
        const el = child as HTMLElement;
        if (el.hidden) {
          continue;
        }
        const cs = getComputedStyle(el);
        if (cs.display === 'none' || cs.position === 'fixed' ||
            cs.position === 'absolute') {
          continue;
        }
        const cr = el.getBoundingClientRect();
        if (cr.height > 0) {
          aboveH += cr.height + (parseFloat(cs.marginTop) || 0) +
              (parseFloat(cs.marginBottom) || 0);
        }
      }
      const bottomReserve = this.anchorPagination
          ? Math.max(padBottom, 40) + hostPadBottom
          : padBottom + hostPadBottom + 40;
      h = Math.max(64, Math.floor(containerH - aboveH - bottomReserve));
    } else {
      const top = Math.max(0, Math.round(rect.top || 220));
      h = Math.max(64, Math.round(containerH - top - 56));
    }
    const cw = Math.max(320, Math.round((parent?.clientWidth) || w));
    const ch = Math.max(240, Math.round(containerH));
    if (Math.abs(w - this.viewportW_) >= 2 ||
        Math.abs(h - this.viewportH_) >= 2 ||
        Math.abs(cw - this.canvasW_) >= 2 ||
        Math.abs(ch - this.canvasH_) >= 2) {
      this.viewportW_ = w;
      this.viewportH_ = h;
      this.canvasW_ = cw;
      this.canvasH_ = ch;
    }
  }

  isInEditMode(): boolean {
    return this.editMode_;
  }

  exitEditMode() {
    this.editMode_ = false;
    this.editingIndex_ = -1;
    this.editingChildIndex_ = -1;
  }

  openFolder(index: number, focusTitle = false) {
    const folder = this.sites[index];
    if (!folder || !isSiteFolder(folder)) {
      return;
    }
    if (this.folderCloseTimer_) {
      window.clearTimeout(this.folderCloseTimer_);
      this.folderCloseTimer_ = 0;
    }
    this.folderClosing_ = false;
    this.folderVisible_ = false;
    this.openFolderIndex_ = index;
    this.folderOpen = true;
    this.folderPage_ = 0;
    this.editingChildIndex_ = -1;
    this.folderTitleDraft_ = folder.title || '新建文件夹';
    this.childDragMode_ = '';
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    void this.updateComplete.then(() => {
      void this.offsetWidth;
      requestAnimationFrame(() => {
        if (this.openFolderIndex_ === index && !this.folderClosing_) {
          this.folderVisible_ = true;
        }
      });
      if (focusTitle) {
        const input = this.shadowRoot.querySelector<HTMLInputElement>(
            '.bo-folder-title-input');
        input?.focus();
        input?.select();
      }
    });
  }

  closeFolder(immediate = false): boolean {
    if (this.openFolderIndex_ < 0 || (!immediate && this.folderClosing_)) {
      if (immediate) {
        this.folderOpen = false;
      }
      return false;
    }
    if (this.folderCloseTimer_) {
      window.clearTimeout(this.folderCloseTimer_);
      this.folderCloseTimer_ = 0;
    }
    this.editMode_ = false;
    this.editingIndex_ = -1;
    this.editingChildIndex_ = -1;
    if (immediate) {
      this.openFolderIndex_ = -1;
      this.folderOpen = false;
      this.folderVisible_ = false;
      this.folderClosing_ = false;
      this.folderPage_ = 0;
      this.childDragMode_ = '';
      this.draggingChildIndex_ = -1;
      this.dragOverChildIndex_ = -1;
      return true;
    }
    this.folderVisible_ = false;
    this.folderClosing_ = true;
    this.folderCloseTimer_ = window.setTimeout(() => {
      this.folderCloseTimer_ = 0;
      this.openFolderIndex_ = -1;
      this.folderOpen = false;
      this.folderClosing_ = false;
      this.folderPage_ = 0;
      this.childDragMode_ = '';
      this.draggingChildIndex_ = -1;
      this.dragOverChildIndex_ = -1;
    }, 200);
    return true;
  }

  private computeFolderMetrics_() {
    const m = this.computeFluidMetrics_();
    const scale = computeCanvasScale(this.canvasW_, this.canvasH_);
    const folder = this.getOpenFolder_();
    const childCount = folder?.children?.length || 0;
    const tileW = m.effectiveIconSize + 16;
    const labelH = this.config.hideIconLabel ? 0 : (m.labelSize + 4 + 9);
    const tileH = m.effectiveIconSize + labelH + 10;
    const folderGapX = Math.round(Math.min(48 * scale, Math.max(18, m.gapX * 0.58)));
    const folderGapY = Math.round(Math.min(36 * scale, Math.max(16, m.gapY * 0.44)));
    const maxInnerW = Math.min(
        m.gridW,
        Math.max(tileW, Math.floor((window.innerWidth || this.viewportW_) * 0.86) - 160));
    const maxCols = Math.max(
        1, Math.min(6, Math.floor((maxInnerW + folderGapX) / (tileW + folderGapX))));
    const cols = Math.max(1, Math.min(maxCols, childCount || 1));
    const ch = this.canvasH_ || window.innerHeight || 800;
    const maxGridH = Math.max(
        tileH, Math.min(Math.floor(ch * 0.58), Math.floor(ch - 200)));
    const rows = Math.max(
        1, Math.min(6, Math.floor((maxGridH + folderGapY) / (tileH + folderGapY))));
    const pageSize = Math.max(1, cols * rows);
    const totalPages = Math.max(1, Math.ceil(childCount / pageSize));
    const safePage = Math.min(this.folderPage_, totalPages - 1);
    const gridW = cols * tileW + Math.max(0, cols - 1) * folderGapX;
    const fullGridH = rows * tileH + Math.max(0, rows - 1) * folderGapY;
    const hasArrows = this.config.showPageArrows && totalPages > 1;
    const dialogW = Math.min(
        Math.floor((window.innerWidth || this.viewportW_) * 0.92),
        gridW + (hasArrows ? 160 : 72));
    return {
      cols,
      rows,
      pageSize,
      totalPages,
      safePage,
      gridW,
      fullGridH,
      dialogW,
      gapX: folderGapX,
      gapY: folderGapY,
      effectiveIconSize: m.effectiveIconSize,
      labelSize: m.labelSize,
    };
  }

  protected getFolderInfo_() {
    const fm = this.computeFolderMetrics_();
    return {
      cols: fm.cols,
      rows: fm.rows,
      safePage: fm.safePage,
      totalPages: fm.totalPages,
    };
  }

  protected getFolderPages_(): Array<{pageIndex: number, cells: RenderedChildPreview[]}> {
    const folder = this.getOpenFolder_();
    if (!folder || !folder.children) {
      return [];
    }
    const fm = this.computeFolderMetrics_();
    const pages: Array<{pageIndex: number, cells: RenderedChildPreview[]}> = [];
    for (let pageIndex = 0; pageIndex < fm.totalPages; pageIndex++) {
      const start = pageIndex * fm.pageSize;
      const end = Math.min(start + fm.pageSize, folder.children.length);
      const cells = folder.children.slice(start, end).map(
          (child, localIdx) => this.buildChildPreview_(child, start + localIdx));
      pages.push({pageIndex, cells});
    }
    return pages;
  }

  private buildPaginationDots_(
      totalPages: number, safePage: number, maxDots = 9): PaginationDotItem[] {
    if (totalPages <= 0) {
      return [];
    }
    if (totalPages <= maxDots) {
      return Array.from({length: totalPages}, (_, i) => ({
        page: i,
        active: i === safePage,
        edge: false,
      }));
    }
    const half = Math.floor(maxDots / 2);
    const start = Math.max(0, Math.min(safePage - half, totalPages - maxDots));
    const end = start + maxDots - 1;
    const dots: PaginationDotItem[] = [];
    for (let i = start; i <= end; i++) {
      dots.push({
        page: i,
        active: i === safePage,
        edge: (i === start && start > 0) || (i === end && end < totalPages - 1),
      });
    }
    return dots;
  }

  protected getVisibleFolderPageDots_(): PaginationDotItem[] {
    const fm = this.computeFolderMetrics_();
    return this.buildPaginationDots_(fm.totalPages, fm.safePage, 9);
  }

  protected getFolderDialogStyle_(): string {
    const fm = this.computeFolderMetrics_();
    return `width: ${fm.dialogW}px;`;
  }

  protected getFolderGridStyle_(): string {
    const fm = this.computeFolderMetrics_();
    const styles = [
      `grid-template-columns: repeat(${fm.cols}, minmax(0, 1fr))`,
      `grid-template-rows: repeat(${fm.rows}, auto)`,
      `--bo-icon-size: ${fm.effectiveIconSize}px`,
      `--bo-label-size: ${fm.labelSize}px`,
      `--bo-label-line-height: ${fm.labelSize + 4}px`,
      `--bo-icon-radius: ${this.config.iconRadius}%`,
      `width: ${fm.gridW}px`,
      `column-gap: ${fm.gapX}px`,
      `row-gap: ${fm.gapY}px`,
    ];
    if (fm.totalPages > 1) {
      styles.push(`min-height: ${fm.fullGridH}px`);
    }
    return styles.join('; ');
  }

  protected getFolderTrackStyle_(): string {
    const fm = this.computeFolderMetrics_();
    return `transform: translate3d(-${fm.safePage * 100}%, 0, 0);`;
  }

  private buildChildPreview_(
      child: BrowseokaySite, globalChildIdx: number): RenderedChildPreview {
    const box = this.getIconBoxInfo_(child);
    return {
      globalChildIdx,
      site: child,
      mode: box.mode,
      preset: box.preset,
      extraClass: box.extraClass,
      inlineStyle: box.inlineStyle,
      favUrl: box.imgUrl,
      failKey: box.failKey,
      customIconSrc: toWebUiImageUrl(child.customIconUrl),
      glyph: getSiteGlyphText(child),
      showFavicon: Boolean(box.imgUrl),
    };
  }

  private computeFluidMetrics_() {
    const scale = computeCanvasScale(this.canvasW_, this.canvasH_);
    const rawIcon = Math.min(200, Math.max(48, Math.round(this.config.iconSize || 72)));
    const rawGapX = Math.min(100, Math.max(16, Math.round(this.config.gridColGap ?? 36)));
    const rawGapY = Math.min(100, Math.max(16, Math.round(this.config.gridRowGap ?? 36)));
    const rawLabel = Math.min(20, Math.max(10, Math.round(this.config.labelSize || 12)));

    const iconSize = Math.round(Math.min(180, Math.max(38, rawIcon * scale)));
    const gapX = Math.round(Math.min(110, Math.max(10, rawGapX * scale)));
    const gapY = Math.round(Math.min(110, Math.max(12, rawGapY * scale)));
    const gridWidthPct =
        Math.min(100, Math.max(50, Math.round(this.config.gridWidthPct || 84)));
    const labelSize = Math.round(
        Math.min(20, Math.max(10, rawLabel * (0.78 + 0.22 * scale))));
    const sidePad = Math.round(Math.min(88, Math.max(60, this.viewportW_ * 0.05)));
    const maxInnerW = Math.max(180, this.viewportW_ - sidePad * 2);
    const gridW = Math.max(180, Math.floor(maxInnerW * (gridWidthPct / 100)));
    const labelH = this.config.hideIconLabel ? 0 : (labelSize + 4 + 9);
    const maxIconByWidth = Math.floor((gridW - gapX) / 2) - 16;
    const maxIconByHeight = Math.floor(this.viewportH_ - labelH - 10);
    const effectiveIconSize = Math.max(
        36, Math.min(iconSize, maxIconByWidth, maxIconByHeight));
    const tileW = effectiveIconSize + 16;
    const tileH = effectiveIconSize + labelH + 10;
    const cols = Math.max(
        2, Math.min(16, Math.floor((gridW + gapX) / (tileW + gapX))));
    const baseRows = Math.max(
        1, Math.min(10, Math.floor((this.viewportH_ + gapY) / (tileH + gapY))));
    let rows = baseRows;
    let effectiveGapY = gapY;
    if (baseRows < 10) {
      const nextRows = baseRows + 1;
      const needed = nextRows * tileH + (nextRows - 1) * gapY;
      if (needed > this.viewportH_ && needed <= this.viewportH_ * 1.10) {
        const tightened =
            Math.floor((this.viewportH_ - nextRows * tileH) / (nextRows - 1));
        const minAllowed = Math.max(14, Math.round(gapY * 0.65));
        if (tightened >= minAllowed) {
          rows = nextRows;
          effectiveGapY = tightened;
        }
      }
    }
    const fullGridH = rows * tileH + Math.max(0, rows - 1) * effectiveGapY;
    return {
      cols,
      rows,
      gridW,
      effectiveIconSize,
      gapX,
      gapY: effectiveGapY,
      tileH,
      fullGridH,
      labelSize,
    };
  }

  protected getGridInfo_() {
    const m = this.computeFluidMetrics_();
    const pageSize = m.rows * m.cols;
    const totalSlots = this.sites.length + 1;
    const totalPages = Math.max(1, Math.ceil(totalSlots / pageSize));
    const safePage = Math.min(this.currentPage_, totalPages - 1);
    return {
      rows: m.rows,
      cols: m.cols,
      safePage,
      totalPages,
    };
  }

  protected getRenderedPages_(): RenderedPage[] {
    const m = this.computeFluidMetrics_();
    const pageSize = m.rows * m.cols;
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
            const folder = isSiteFolder(site);
            const folderPreviews = folder
                ? (site.children || []).slice(0, 9).map(
                      (child, ci) => this.buildChildPreview_(child, ci))
                : [];
            const box = this.getIconBoxInfo_(site);
            return {
              globalIdx,
              site,
              isFolder: folder,
              folderPreviews,
              mode: box.mode,
              preset: box.preset,
              extraClass: box.extraClass,
              inlineStyle: box.inlineStyle,
              favUrl: box.imgUrl,
              failKey: box.failKey,
              customIconSrc: toWebUiImageUrl(site.customIconUrl),
              glyph: getSiteGlyphText(site),
              showFavicon: Boolean(box.imgUrl),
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
    if (Math.abs(this.dragOffsetPx_) > 0.5) {
      return `transform: translate3d(calc(-${info.safePage * 100}% + ${this.dragOffsetPx_.toFixed(1)}px), 0, 0);`;
    }
    return `transform: translate3d(-${info.safePage * 100}%, 0, 0);`;
  }

  protected getHostStyle_(): string {
    const iconOpacity = Math.min(100, Math.max(10, this.config.iconOpacity ?? 75)) / 100;
    const m = this.computeFluidMetrics_();
    const parts = [
      `--bo-icon-size: ${m.effectiveIconSize}px`,
      `--bo-icon-radius: ${this.config.iconRadius}%`,
      `--bo-icon-opacity: ${iconOpacity.toFixed(2)}`,
      `--bo-label-size: ${m.labelSize}px`,
      `--bo-label-line-height: ${m.labelSize + 4}px`,
    ];
    if (this.config.labelColor) {
      parts.push(`--bo-label-color: ${this.config.labelColor}`);
    }
    return parts.join('; ');
  }

  protected getVisiblePageDots_(): PaginationDotItem[] {
    const info = this.getGridInfo_();
    return this.buildPaginationDots_(info.totalPages, info.safePage, 9);
  }

  protected getGridStyle_(): string {
    const m = this.computeFluidMetrics_();
    const pageSize = m.rows * m.cols;
    const totalSlots = this.sites.length + 1;
    const totalPages = Math.max(1, Math.ceil(totalSlots / pageSize));
    const singleSparse = totalSlots <= pageSize && totalSlots < m.cols;
    const trackCols = singleSparse
        ? `repeat(${Math.max(1, totalSlots)}, minmax(0, ${m.effectiveIconSize + 32}px))`
        : `repeat(${m.cols}, minmax(0, 1fr))`;
    const styles = [
      `grid-template-columns: ${trackCols}`,
      `grid-template-rows: repeat(${m.rows}, auto)`,
      `justify-content: ${singleSparse ? 'center' : 'stretch'}`,
      `--bo-icon-size: ${m.effectiveIconSize}px`,
      `--bo-label-size: ${m.labelSize}px`,
      `--bo-label-line-height: ${m.labelSize + 4}px`,
      `--bo-icon-radius: ${this.config.iconRadius}%`,
      `width: ${m.gridW}px`,
      `column-gap: ${m.gapX}px`,
      `row-gap: ${m.gapY}px`,
    ];
    if (totalPages > 1) {
      styles.push(`min-height: ${m.fullGridH}px`);
    }
    return styles.join('; ');
  }

  protected getSolidTextStyle_(site: BrowseokaySite, glyph: string): string {
    const m = this.computeFluidMetrics_();
    const userPx = Math.min(32, Math.max(12, site.iconFontSize || 20));
    const units = Array.from(glyph || 'A').reduce(
        (sum, ch) => sum + (/[\u3000-\u9fff\uf900-\ufaff\uff00-\uffef]/.test(ch) ? 1.85 : 1),
        0);
    const fitRatio = Math.min(0.42, 0.80 / Math.max(1.4, units * 0.56));
    const px = Math.max(10, Math.min(userPx, Math.floor(m.effectiveIconSize * fitRatio)));
    return `font-size: ${px}px;`;
  }

  private getIconBoxInfo_(site: BrowseokaySite) {
    const mode = site.iconMode || 'default';
    const preset = mode === 'default' ? resolveBrandPreset(site) : null;
    const simpleFailKey = `simple:${site.url}`;
    const lobeFailKey = `lobe:${site.url}`;
    const favFailKey = `favicon:${site.url}`;
    const simpleIcon = mode === 'default' && !preset &&
            !this.failedUrls_.includes(simpleFailKey)
        ? resolveSimpleIcon(site.url)
        : null;
    const lobeIcon = mode === 'lobe' && !this.failedUrls_.includes(lobeFailKey)
        ? resolveLobeIcon(site.url)
        : null;
    const favFailed = this.failedUrls_.includes(favFailKey);
    const style = this.config.iconStyle || 'original';
    let bg = '';
    let fg = '#fff';
    let extraClass = '';
    let imgUrl = '';
    let failKey = favFailKey;

    if (mode === 'custom' && site.customIconUrl) {
      extraClass = 'mode-custom';
    } else if (mode === 'solid') {
      bg = site.solidColor || '#14b8a6';
      extraClass = 'mode-solid';
    } else if (mode === 'mono') {
      bg = '#18181b';
      fg = '#fff';
      extraClass = 'mode-brand';
    } else if (mode === 'lobe') {
      if (lobeIcon) {
        bg = '#fff';
        fg = '#18181b';
        imgUrl = lobeIcon.svgUrl;
        failKey = lobeFailKey;
      } else if (!favFailed) {
        bg = '#fff';
        fg = '#18181b';
        imgUrl = favicon2Url(site.url);
        failKey = favFailKey;
      } else {
        bg = getSiteFallbackGradient(site.url);
        fg = '#fff';
      }
      extraClass = 'mode-brand';
    } else if (mode === 'favicon') {
      if (!favFailed) {
        bg = '#fff';
        fg = '#18181b';
        imgUrl = favicon2Url(site.url);
        failKey = favFailKey;
      } else {
        bg = getSiteFallbackGradient(site.url);
        fg = '#fff';
      }
      extraClass = 'mode-brand';
    } else if (preset) {
      bg = preset.bg;
      fg = preset.fg;
      extraClass = 'mode-brand';
    } else if (simpleIcon) {
      bg = simpleIcon.bg;
      fg = simpleIcon.fg;
      imgUrl = simpleIcon.svgUrl;
      failKey = simpleFailKey;
      extraClass = 'mode-brand';
    } else if (!favFailed) {
      bg = '#fff';
      fg = '#18181b';
      imgUrl = favicon2Url(site.url);
      failKey = favFailKey;
      extraClass = 'mode-brand';
    } else {
      bg = getSiteFallbackGradient(site.url);
      fg = '#fff';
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

    return {
      mode,
      preset,
      extraClass,
      inlineStyle,
      imgUrl,
      failKey,
    };
  }

  protected onFaviconImgError_(e: Event) {
    const key = (e.currentTarget as HTMLElement).dataset['failKey'] || '';
    if (key && !this.failedUrls_.includes(key)) {
      this.failedUrls_ = [...this.failedUrls_, key];
    }
  }

  protected onTileClick_(e: Event) {
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    const site = this.sites[index];
    if (!site) {
      return;
    }
    if (isSiteFolder(site)) {
      e.preventDefault();
      this.openFolder(index, false);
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
    const site = this.sites[index];
    if (site && isSiteFolder(site)) {
      this.fire('bo-folder-contextmenu', {
        index,
        x: e.clientX,
        y: e.clientY,
      });
      return;
    }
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
    this.dragMode_ = '';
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
    const el = e.currentTarget as HTMLElement;
    const idx = Number(el.dataset['index']);
    if (Number.isNaN(idx) || idx === this.draggingIndex_) {
      return;
    }
    this.dragOverIndex_ = idx;
    const draggedItem = this.sites[this.draggingIndex_];
    const rect = el.getBoundingClientRect();
    const relX = (e.clientX - rect.left) / Math.max(1, rect.width);
    if (draggedItem && !isSiteFolder(draggedItem) &&
        relX >= 0.22 && relX <= 0.78) {
      this.dragMode_ = 'merge';
    } else {
      this.dragMode_ = relX < 0.5 ? 'before' : 'after';
    }
  }

  protected onTileDragleave_(e: DragEvent) {
    const idx = Number((e.currentTarget as HTMLElement).dataset['index']);
    if (this.dragOverIndex_ === idx) {
      this.dragOverIndex_ = -1;
      this.dragMode_ = '';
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
    const mode = this.dragMode_;
    this.draggingIndex_ = -1;
    this.dragOverIndex_ = -1;
    this.dragMode_ = '';
    if (fromIndex < 0 || toIndex < 0 || fromIndex === toIndex ||
        fromIndex >= this.sites.length || toIndex >= this.sites.length) {
      return;
    }
    const dragged = this.sites[fromIndex];
    if (mode === 'merge' && dragged && !isSiteFolder(dragged)) {
      this.fire('bo-group-sites', {fromIndex, toIndex});
      return;
    }
    let insertIdx = toIndex + (mode === 'after' ? 1 : 0);
    if (fromIndex < insertIdx) {
      insertIdx--;
    }
    insertIdx = Math.max(0, Math.min(this.sites.length - 1, insertIdx));
    if (insertIdx !== fromIndex) {
      this.fire('bo-reorder-sites', {fromIndex, toIndex: insertIdx});
    }
  }

  protected onTileDragend_() {
    this.draggingIndex_ = -1;
    this.dragOverIndex_ = -1;
    this.dragMode_ = '';
  }

  protected onRemoveBtnClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    const site = this.sites[index];
    if (site && isSiteFolder(site)) {
      this.fire('bo-dissolve-folder', {folderIndex: index});
      return;
    }
    this.fire('bo-remove-site', {index});
  }

  protected getOpenFolder_(): BrowseokaySite|null {
    if (this.openFolderIndex_ < 0 || this.openFolderIndex_ >= this.sites.length) {
      return null;
    }
    const item = this.sites[this.openFolderIndex_];
    return isSiteFolder(item) ? item! : null;
  }

  protected onFolderPageDotClick_(e: Event) {
    const target = Number((e.currentTarget as HTMLElement).dataset['page']) || 0;
    this.folderPage_ = target;
  }

  protected isPageLoop_(): boolean {
    return this.config.pageLoop !== false;
  }

  private stepPage_(current: number, dir: number, totalPages: number): number {
    if (totalPages <= 1) {
      return 0;
    }
    if (this.isPageLoop_()) {
      return ((current + dir) % totalPages + totalPages) % totalPages;
    }
    return Math.min(totalPages - 1, Math.max(0, current + dir));
  }

  protected onFolderPrevPageClick_() {
    const info = this.getFolderInfo_();
    this.folderPage_ = this.stepPage_(info.safePage, -1, info.totalPages);
  }

  protected onFolderNextPageClick_() {
    const info = this.getFolderInfo_();
    this.folderPage_ = this.stepPage_(info.safePage, 1, info.totalPages);
  }

  protected onFolderBackdropClick_(e: Event) {
    if (e.target === e.currentTarget) {
      this.closeFolder();
    }
  }

  protected onFolderShellClick_(e: Event) {
    if (e.target === e.currentTarget) {
      this.closeFolder();
    }
  }

  protected onFolderBackdropDragover_(e: DragEvent) {
    if (this.draggingChildIndex_ >= 0) {
      e.preventDefault();
      if (e.dataTransfer) {
        e.dataTransfer.dropEffect = 'move';
      }
    }
  }

  protected onFolderBackdropDrop_(e: DragEvent) {
    if (this.draggingChildIndex_ < 0 || this.openFolderIndex_ < 0) {
      return;
    }
    e.preventDefault();
    const folderIndex = this.openFolderIndex_;
    const childIndex = this.draggingChildIndex_;
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    this.fire('bo-extract-from-folder', {folderIndex, childIndex});
    const folder = this.sites[folderIndex];
    if (!folder || (folder.children?.length || 0) <= 2) {
      this.closeFolder();
    }
  }

  protected onFolderDialogDragover_(e: DragEvent) {
    if (this.draggingChildIndex_ >= 0) {
      e.preventDefault();
    }
  }

  protected onFolderDialogDrop_(e: DragEvent) {
    // Dropped inside the folder box (not on a specific child tile): keep inside.
    e.stopPropagation();
    this.dragOverChildIndex_ = -1;
  }

  protected onFolderTitleInput_(e: Event) {
    this.folderTitleDraft_ = (e.target as HTMLInputElement).value;
  }

  protected onFolderTitleBlur_() {
    if (this.openFolderIndex_ < 0) {
      return;
    }
    const clean = this.folderTitleDraft_.trim() || '新建文件夹';
    this.folderTitleDraft_ = clean;
    this.fire('bo-rename-folder', {
      folderIndex: this.openFolderIndex_,
      title: clean,
    });
  }

  protected onFolderTitleKeydown_(e: KeyboardEvent) {
    if (e.key === 'Enter') {
      (e.currentTarget as HTMLInputElement).blur();
    } else if (e.key === 'Escape') {
      e.stopPropagation();
      (e.currentTarget as HTMLInputElement).blur();
      this.closeFolder();
    }
  }

  protected onFolderDialogClick_(e: Event) {
    if (!this.editMode_) {
      return;
    }
    const path = e.composedPath();
    const onInteractive = path.some(node => {
      if (!(node instanceof Element)) {
        return false;
      }
      return node.classList.contains('bo-tile') ||
          node.classList.contains('bo-folder-title-input') ||
          node.classList.contains('bo-page-arrow') ||
          node.classList.contains('bo-page-dot');
    });
    if (!onInteractive) {
      this.exitEditMode();
    }
  }

  protected onChildTileClick_(e: Event) {
    const folderIndex = this.openFolderIndex_;
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    const folder = this.getOpenFolder_();
    const child = folder?.children?.[childIndex];
    if (!child) {
      return;
    }
    if (this.editMode_) {
      e.preventDefault();
      this.editingChildIndex_ = childIndex;
      this.fire('bo-edit-site', {index: folderIndex, childIndex});
      return;
    }
    const target = normalizeSiteUrl(child.url);
    if (!target) {
      return;
    }
    this.closeFolder(true);
    if (this.config.openSiteNewTab) {
      window.open(target, '_blank', 'noopener');
    } else {
      window.location.href = target;
    }
  }

  protected onChildTileContextmenu_(e: MouseEvent) {
    e.preventDefault();
    e.stopPropagation();
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    if (this.openFolderIndex_ < 0 || Number.isNaN(childIndex)) {
      return;
    }
    this.editMode_ = true;
    this.editingChildIndex_ = childIndex;
    this.fire('bo-edit-site', {
      index: this.openFolderIndex_,
      childIndex,
    });
  }

  protected onChildTileDragstart_(e: DragEvent) {
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    if (Number.isNaN(childIndex)) {
      return;
    }
    this.draggingChildIndex_ = childIndex;
    this.childDragMode_ = '';
    if (e.dataTransfer) {
      e.dataTransfer.effectAllowed = 'move';
      e.dataTransfer.setData('text/plain', String(childIndex));
    }
  }

  protected onChildTileDragover_(e: DragEvent) {
    e.preventDefault();
    e.stopPropagation();
    if (e.dataTransfer) {
      e.dataTransfer.dropEffect = 'move';
    }
    const el = e.currentTarget as HTMLElement;
    const childIndex = Number(el.dataset['childIndex']);
    if (!Number.isNaN(childIndex) && childIndex !== this.draggingChildIndex_) {
      this.dragOverChildIndex_ = childIndex;
      const rect = el.getBoundingClientRect();
      const relX = (e.clientX - rect.left) / Math.max(1, rect.width);
      this.childDragMode_ = relX < 0.5 ? 'before' : 'after';
    }
  }

  protected onChildTileDragleave_(e: DragEvent) {
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    if (this.dragOverChildIndex_ === childIndex) {
      this.dragOverChildIndex_ = -1;
      this.childDragMode_ = '';
    }
  }

  protected onChildTileDrop_(e: DragEvent) {
    e.preventDefault();
    e.stopPropagation();
    const el = e.currentTarget as HTMLElement;
    const toChildIndex = Number(el.dataset['childIndex']);
    const rawFrom = e.dataTransfer?.getData('text/plain');
    const fromChildIndex = this.draggingChildIndex_ >= 0
        ? this.draggingChildIndex_
        : (rawFrom ? Number(rawFrom) : -1);
    const mode = this.childDragMode_;
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    this.childDragMode_ = '';
    const folder = this.getOpenFolder_();
    const len = folder?.children?.length || 0;
    if (this.openFolderIndex_ < 0 || fromChildIndex < 0 || toChildIndex < 0 ||
        fromChildIndex === toChildIndex || len <= 0) {
      return;
    }
    let insertIdx = toChildIndex + (mode === 'after' ? 1 : 0);
    if (fromChildIndex < insertIdx) {
      insertIdx--;
    }
    insertIdx = Math.max(0, Math.min(len - 1, insertIdx));
    if (insertIdx !== fromChildIndex) {
      this.fire('bo-reorder-folder-child', {
        folderIndex: this.openFolderIndex_,
        fromChildIndex,
        toChildIndex: insertIdx,
      });
    }
  }

  protected onChildTileDragend_() {
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    this.childDragMode_ = '';
  }

  protected onChildRemoveClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    const folderIndex = this.openFolderIndex_;
    if (folderIndex < 0 || Number.isNaN(childIndex)) {
      return;
    }
    const folder = this.sites[folderIndex];
    this.fire('bo-remove-folder-child', {folderIndex, childIndex});
    if (!folder || (folder.children?.length || 0) <= 2) {
      this.closeFolder();
    }
  }

  protected onChildExtractClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    const folderIndex = this.openFolderIndex_;
    if (folderIndex < 0 || Number.isNaN(childIndex)) {
      return;
    }
    const folder = this.sites[folderIndex];
    this.fire('bo-extract-from-folder', {folderIndex, childIndex});
    if (!folder || (folder.children?.length || 0) <= 2) {
      this.closeFolder();
    }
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
    this.setPage_(this.stepPage_(info.safePage, -1, info.totalPages));
  }

  protected onNextPageClick_() {
    const info = this.getGridInfo_();
    this.setPage_(this.stepPage_(info.safePage, 1, info.totalPages));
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

  private applyRubberBand_(rawPx: number, safePage: number, totalPages: number):
      number {
    if (this.isPageLoop_() && totalPages > 1) {
      const atWrapEdge =
          (safePage <= 0 && rawPx > 0) ||
          (safePage >= totalPages - 1 && rawPx < 0);
      return atWrapEdge ? rawPx * 0.85 : rawPx;
    }
    const atStart = safePage <= 0 && rawPx > 0;
    const atEnd = safePage >= totalPages - 1 && rawPx < 0;
    if (!atStart && !atEnd) {
      return rawPx;
    }
    const sign = rawPx >= 0 ? 1 : -1;
    const mag = Math.abs(rawPx);
    // iPadOS-style soft rubber-band resistance at page boundaries.
    return sign * ((mag * 0.28) / (1 + mag / 320));
  }

  private getViewportWidth_(): number {
    const vp = this.shadowRoot.querySelector('.bo-pages-viewport');
    return vp ? Math.max(320, vp.clientWidth) : Math.max(320, window.innerWidth);
  }

  private finishSwipe_(velocityHint: number) {
    if (this.wheelSettleTimer_) {
      window.clearTimeout(this.wheelSettleTimer_);
      this.wheelSettleTimer_ = 0;
    }
    const info = this.getGridInfo_();
    const width = this.getViewportWidth_();
    const offset = this.dragOffsetPx_;
    const distThreshold = width * 0.14;
    let dir = 0;
    if (offset <= -distThreshold || (velocityHint < -0.35 && offset < -36)) {
      dir = 1;
    } else if (offset >= distThreshold || (velocityHint > 0.35 && offset > 36)) {
      dir = -1;
    }
    this.isDraggingTrack_ = false;
    this.dragOffsetPx_ = 0;
    this.rawTrackDragPx_ = 0;
    this.lastWheelDx_ = 0;
    if (dir !== 0) {
      const nextPage = this.stepPage_(info.safePage, dir, info.totalPages);
      if (nextPage !== info.safePage) {
        this.wheelSnapDir_ = dir;
        this.wheelLockedUntil_ = Date.now() + 340;
        this.setPage_(nextPage);
      }
    }
  }

  private isInteractiveTarget_(path: EventTarget[]): boolean {
    for (const node of path) {
      if (!(node instanceof Element)) {
        continue;
      }
      const tag = node.tagName.toLowerCase();
      if (tag === 'input' || tag === 'textarea' || tag === 'button' ||
          tag === 'a' || tag === 'ntp-searchbox' ||
          node.classList.contains('bo-tile') ||
          node.id === 'searchboxContainer' || node.id === 'boEngineMenu' ||
          node.id === 'boContextMenu' || node.id === 'boSyncConflictCard' ||
          node.id === 'boBottomActions') {
        return true;
      }
    }
    return false;
  }

  private onWindowPointerDown_(e: PointerEvent) {
    if (e.button !== 0 || this.config.pageAnimation === 'fade' ||
        this.openFolderIndex_ >= 0) {
      return;
    }
    const info = this.getGridInfo_();
    if (info.totalPages <= 1) {
      return;
    }
    if (this.isInteractiveTarget_(e.composedPath())) {
      return;
    }
    this.pointerActive_ = true;
    this.pointerId_ = e.pointerId;
    this.pointerStartX_ = e.clientX;
    this.pointerStartY_ = e.clientY;
    this.pointerLastX_ = e.clientX;
    this.pointerLastTs_ = performance.now();
    this.pointerVelocityX_ = 0;
    this.pointerLockedAxis_ = '';
  }

  private onWindowPointerMove_(e: PointerEvent) {
    if (!this.pointerActive_ || e.pointerId !== this.pointerId_) {
      return;
    }
    const dx = e.clientX - this.pointerStartX_;
    const dy = e.clientY - this.pointerStartY_;
    if (!this.pointerLockedAxis_) {
      if (Math.hypot(dx, dy) < 10) {
        return;
      }
      this.pointerLockedAxis_ = Math.abs(dx) >= Math.abs(dy) ? 'x' : 'y';
      if (this.pointerLockedAxis_ === 'y') {
        this.pointerActive_ = false;
        return;
      }
      this.isDraggingTrack_ = true;
    }
    const now = performance.now();
    const dt = Math.max(1, now - this.pointerLastTs_);
    this.pointerVelocityX_ = (e.clientX - this.pointerLastX_) / dt;
    this.pointerLastX_ = e.clientX;
    this.pointerLastTs_ = now;

    const info = this.getGridInfo_();
    this.dragOffsetPx_ =
        this.applyRubberBand_(dx, info.safePage, info.totalPages);
  }

  private onWindowPointerUp_(e: PointerEvent) {
    if (!this.pointerActive_ || e.pointerId !== this.pointerId_) {
      return;
    }
    this.pointerActive_ = false;
    this.pointerId_ = -1;
    if (this.pointerLockedAxis_ === 'x') {
      this.finishSwipe_(this.pointerVelocityX_);
    }
    this.pointerLockedAxis_ = '';
  }

  private onWindowKeyDown_(e: KeyboardEvent) {
    if (e.key === 'Escape') {
      if (this.editMode_) {
        this.exitEditMode();
        e.preventDefault();
        return;
      }
      if (this.openFolderIndex_ >= 0) {
        this.closeFolder();
        e.preventDefault();
        return;
      }
    }
    if (e.metaKey || e.ctrlKey || e.altKey ||
        (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight')) {
      return;
    }
    if (this.openFolderIndex_ >= 0) {
      const fInfo = this.getFolderInfo_();
      if (fInfo.totalPages <= 1) {
        return;
      }
      for (const node of e.composedPath()) {
        if (node instanceof Element) {
          const tag = node.tagName.toLowerCase();
          if (tag === 'input' || tag === 'textarea') {
            return;
          }
        }
      }
      const dir = e.key === 'ArrowRight' ? 1 : -1;
      const next = this.stepPage_(fInfo.safePage, dir, fInfo.totalPages);
      if (next !== fInfo.safePage) {
        e.preventDefault();
        this.folderPage_ = next;
      }
      return;
    }
    const info = this.getGridInfo_();
    if (info.totalPages <= 1) {
      return;
    }
    for (const node of e.composedPath()) {
      if (node instanceof Element) {
        const tag = node.tagName.toLowerCase();
        if (tag === 'input' || tag === 'textarea' ||
            node.getAttribute('contenteditable') === 'true' ||
            tag === 'ntp-searchbox') {
          return;
        }
      }
    }
    const dir = e.key === 'ArrowRight' ? 1 : -1;
    const nextPage = this.stepPage_(info.safePage, dir, info.totalPages);
    if (nextPage !== info.safePage) {
      e.preventDefault();
      this.setPage_(nextPage);
    }
  }

  handleWheelNavigation(e: WheelEvent): boolean {
    if (this.openFolderIndex_ >= 0) {
      const fInfo = this.getFolderInfo_();
      if (fInfo.totalPages <= 1 || e.ctrlKey) {
        return false;
      }
      const useX = Math.abs(e.deltaX) >= Math.abs(e.deltaY);
      const delta = useX ? e.deltaX : e.deltaY;
      if (Math.abs(delta) < 1.5) {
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
      if (Math.abs(this.wheelAccum_) >= 40) {
        const dir = this.wheelAccum_ > 0 ? 1 : -1;
        this.wheelAccum_ = 0;
        this.wheelLockedUntil_ = now + 320;
        const next = this.stepPage_(fInfo.safePage, dir, fInfo.totalPages);
        if (next !== fInfo.safePage) {
          this.folderPage_ = next;
        }
      }
      return true;
    }
    const info = this.getGridInfo_();
    if (info.totalPages <= 1 || e.ctrlKey) {
      return false;
    }
    const useX = Math.abs(e.deltaX) >= Math.abs(e.deltaY);
    const delta = useX ? e.deltaX : e.deltaY;
    if (Math.abs(delta) < 1.5) {
      return false;
    }

    e.preventDefault();
    const now = Date.now();

    // Horizontal trackpad gesture: real-time iPadOS-style finger tracking with
    // rubber-band edge resistance and inertia-safe snapping.
    if (useX && this.config.pageAnimation !== 'fade') {
      const curDir = delta > 0 ? 1 : -1;
      if (now < this.wheelLockedUntil_ && curDir === this.wheelSnapDir_) {
        return true;
      }
      this.isDraggingTrack_ = true;
      this.rawTrackDragPx_ -= delta * 1.15;
      this.lastWheelDx_ = -delta;
      this.dragOffsetPx_ = this.applyRubberBand_(
          this.rawTrackDragPx_, info.safePage, info.totalPages);

      const width = this.getViewportWidth_();
      if (Math.abs(this.dragOffsetPx_) >= width * 0.28) {
        const velHint = this.dragOffsetPx_ < 0 ? -1 : 1;
        this.finishSwipe_(velHint);
        return true;
      }

      if (this.wheelSettleTimer_) {
        window.clearTimeout(this.wheelSettleTimer_);
      }
      this.wheelSettleTimer_ = window.setTimeout(() => {
        const vel = Math.abs(this.lastWheelDx_) >= 14
            ? (this.lastWheelDx_ > 0 ? 0.6 : -0.6)
            : 0;
        this.finishSwipe_(vel);
      }, 95);
      return true;
    }

    // Vertical mouse wheel or fade animation: discrete smooth page step.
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
      this.wheelSnapDir_ = dir;
      this.wheelLockedUntil_ = now + 380;
      const nextPage = this.stepPage_(info.safePage, dir, info.totalPages);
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
