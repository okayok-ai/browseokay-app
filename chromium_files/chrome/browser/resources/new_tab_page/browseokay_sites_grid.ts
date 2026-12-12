// Copyright 2026 Okayok AI

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayNtpConfig, BrowseokaySite, BrandPreset} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, DEFAULT_BO_SITES, favicon2Url, getSiteFallbackGradient, getSiteGlyphText, isSiteFolder, normalizeSiteUrl, resolveBrandPreset, resolveLobeIcon, resolveSimpleIcon, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_sites_grid.css.js';
import {getHtml} from './browseokay_sites_grid.html.js';

export interface RenderedChildPreview {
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
      dragOffsetPx_: {type: Number},
      isDraggingTrack_: {type: Boolean},
      openFolderIndex_: {type: Number},
      folderTitleDraft_: {type: String},
      dragMode_: {type: String},
      draggingChildIndex_: {type: Number},
      dragOverChildIndex_: {type: Number},
      viewportW_: {type: Number},
      viewportH_: {type: Number},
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
  private accessor dragOffsetPx_: number = 0;
  protected accessor isDraggingTrack_: boolean = false;
  private accessor openFolderIndex_: number = -1;
  protected accessor folderTitleDraft_: string = '';
  protected accessor dragMode_: '' | 'merge' | 'before' | 'after' = '';
  protected accessor draggingChildIndex_: number = -1;
  protected accessor dragOverChildIndex_: number = -1;
  private accessor viewportW_: number = 1280;
  private accessor viewportH_: number = 600;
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
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    if (changedProperties.has('config')) {
      requestAnimationFrame(() => this.measureViewport_());
    }
  }

  private measureViewport_() {
    const rect = this.getBoundingClientRect();
    const w = Math.max(320, Math.round(rect.width || window.innerWidth || 1280));
    const top = Math.max(0, Math.round(rect.top || 220));
    const h = Math.max(120, Math.round((window.innerHeight || 800) - top - 68));
    if (Math.abs(w - this.viewportW_) >= 2 ||
        Math.abs(h - this.viewportH_) >= 2) {
      this.viewportW_ = w;
      this.viewportH_ = h;
    }
  }

  exitEditMode() {
    this.editMode_ = false;
    this.editingIndex_ = -1;
  }

  openFolder(index: number, focusTitle = false) {
    const folder = this.sites[index];
    if (!folder || !isSiteFolder(folder)) {
      return;
    }
    this.openFolderIndex_ = index;
    this.folderTitleDraft_ = folder.title || '新建文件夹';
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    if (focusTitle) {
      void this.updateComplete.then(() => {
        const input = this.shadowRoot.querySelector<HTMLInputElement>(
            '.bo-folder-title-input');
        input?.focus();
        input?.select();
      });
    }
  }

  closeFolder(): boolean {
    if (this.openFolderIndex_ < 0) {
      return false;
    }
    this.openFolderIndex_ = -1;
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    return true;
  }

  protected getOpenFolder_(): BrowseokaySite|null {
    if (this.openFolderIndex_ < 0 || this.openFolderIndex_ >= this.sites.length) {
      return null;
    }
    const item = this.sites[this.openFolderIndex_];
    return isSiteFolder(item) ? item! : null;
  }

  protected getOpenFolderCells_(): RenderedChildPreview[] {
    const folder = this.getOpenFolder_();
    if (!folder || !folder.children) {
      return [];
    }
    return folder.children.map(child => this.buildChildPreview_(child));
  }

  private buildChildPreview_(child: BrowseokaySite): RenderedChildPreview {
    const box = this.getIconBoxInfo_(child);
    return {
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
    const iconSize = Math.min(96, Math.max(48, Math.round(this.config.iconSize || 72)));
    const gapX = Math.min(72, Math.max(16, Math.round(this.config.gridColGap ?? 36)));
    const gapY = Math.min(72, Math.max(16, Math.round(this.config.gridRowGap ?? 36)));
    const gridWidthPct =
        Math.min(100, Math.max(50, Math.round(this.config.gridWidthPct || 84)));
    const labelSize = Math.min(20, Math.max(10, Math.round(this.config.labelSize || 12)));
    const sidePad = Math.round(Math.min(84, Math.max(40, this.viewportW_ * 0.048)));
    const maxInnerW = Math.max(180, this.viewportW_ - sidePad * 2);
    const gridW = Math.max(180, Math.floor(maxInnerW * (gridWidthPct / 100)));
    const effectiveIconSize = Math.max(
        40, Math.min(iconSize, Math.floor((gridW - gapX) / 2) - 16));
    const tileW = effectiveIconSize + 16;
    const labelH = this.config.hideIconLabel ? 0 : (labelSize + 4 + 9);
    const tileH = effectiveIconSize + labelH + 10;
    const cols = Math.max(
        2, Math.min(12, Math.floor((gridW + gapX) / (tileW + gapX))));
    const rows = Math.max(
        1, Math.min(8, Math.floor((this.viewportH_ + gapY) / (tileH + gapY))));
    return {
      cols,
      rows,
      gridW,
      effectiveIconSize,
      gapX,
      gapY,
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
                      child => this.buildChildPreview_(child))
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
    const iconOpacity = Math.min(100, Math.max(30, this.config.iconOpacity ?? 100)) / 100;
    const m = this.computeFluidMetrics_();
    const parts = [
      `--bo-icon-opacity: ${iconOpacity.toFixed(2)}`,
      `--bo-label-size: ${m.labelSize}px`,
      `--bo-label-line-height: ${m.labelSize + 4}px`,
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
    const m = this.computeFluidMetrics_();
    const pageSize = m.rows * m.cols;
    const totalSlots = this.sites.length + 1;
    const singleSparse = totalSlots <= pageSize && totalSlots < m.cols;
    const trackCols = singleSparse
        ? `repeat(${Math.max(1, totalSlots)}, minmax(0, ${m.effectiveIconSize + 32}px))`
        : `repeat(${m.cols}, minmax(0, 1fr))`;
    return [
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
    ].join('; ');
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
      this.openFolder(index, true);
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

  protected onFolderDissolveClick_() {
    if (this.openFolderIndex_ < 0) {
      return;
    }
    const folderIndex = this.openFolderIndex_;
    this.closeFolder();
    this.fire('bo-dissolve-folder', {folderIndex});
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
      this.fire('bo-edit-site', {index: folderIndex, childIndex});
      return;
    }
    const target = normalizeSiteUrl(child.url);
    if (!target) {
      return;
    }
    this.closeFolder();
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
    if (e.dataTransfer) {
      e.dataTransfer.effectAllowed = 'move';
      e.dataTransfer.setData('text/plain', String(childIndex));
    }
  }

  protected onChildTileDragover_(e: DragEvent) {
    e.preventDefault();
    e.stopPropagation();
    const childIndex = Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    if (!Number.isNaN(childIndex) && childIndex !== this.draggingChildIndex_) {
      this.dragOverChildIndex_ = childIndex;
    }
  }

  protected onChildTileDrop_(e: DragEvent) {
    e.preventDefault();
    e.stopPropagation();
    const toChildIndex =
        Number((e.currentTarget as HTMLElement).dataset['childIndex']);
    const fromChildIndex = this.draggingChildIndex_;
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
    if (this.openFolderIndex_ < 0 || fromChildIndex < 0 || toChildIndex < 0 ||
        fromChildIndex === toChildIndex) {
      return;
    }
    this.fire('bo-reorder-folder-child', {
      folderIndex: this.openFolderIndex_,
      fromChildIndex,
      toChildIndex,
    });
  }

  protected onChildTileDragend_() {
    this.draggingChildIndex_ = -1;
    this.dragOverChildIndex_ = -1;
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

  private applyRubberBand_(rawPx: number, safePage: number, totalPages: number):
      number {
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
      const nextPage =
          Math.min(info.totalPages - 1, Math.max(0, info.safePage + dir));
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
    if (e.key === 'Escape' && this.openFolderIndex_ >= 0) {
      this.closeFolder();
      e.preventDefault();
      return;
    }
    if (this.openFolderIndex_ >= 0) {
      return;
    }
    if (e.metaKey || e.ctrlKey || e.altKey ||
        (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight')) {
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
    const nextPage =
        Math.min(info.totalPages - 1, Math.max(0, info.safePage + dir));
    if (nextPage !== info.safePage) {
      e.preventDefault();
      this.setPage_(nextPage);
    }
  }

  handleWheelNavigation(e: WheelEvent): boolean {
    if (this.openFolderIndex_ >= 0) {
      return false;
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
