// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySite, IconMode} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_SITES, extractSiteHostname, favicon2Url, fetchBrowseokaySiteTitle, flattenAllSites, getSiteFallbackGradient, getSiteGlyphText, getSiteSolidColor, inferSiteTitleFromUrl, isSiteFolder, normalizeSiteUrl, probeBrowseokaySiteFavicon, RECOMMENDED_SITES, resolveBrandPreset, resolveLobeIcon, resolveSimpleIcon, saveBrowseokayLocalAsset, saveBrowseokayNtpState, sendBrowseokaySitePreview, SOLID_ICON_COLORS, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getHtml} from './browseokay_site_editor_page.html.js';
import {getCss} from './browseokay_subpage_shared.css.js';

export class BrowseokaySiteEditorPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-site-editor-page';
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
      editingIndex: {type: Number},
      editingChildIndex: {type: Number},
      editNonce: {type: Number},
      urlValue_: {type: String},
      urlError_: {type: String},
      titleValue_: {type: String},
      iconMode_: {type: String},
      iconText_: {type: String},
      iconFontSize_: {type: Number},
      solidColor_: {type: String},
      customIconUrl_: {type: String},
      simpleFailed_: {type: Boolean},
      lobeFailed_: {type: Boolean},
      faviconFailed_: {type: Boolean},
      faviconProbedOk_: {type: Boolean},
    };
  }

  accessor sites: BrowseokaySite[] = DEFAULT_BO_SITES;
  accessor editingIndex: number = -1;
  accessor editingChildIndex: number = -1;
  accessor editNonce: number = 0;

  protected accessor urlValue_: string = '';
  protected accessor urlError_: string = '';
  protected accessor titleValue_: string = '';
  protected accessor iconMode_: IconMode = 'favicon';
  protected accessor iconText_: string = '';
  protected accessor iconFontSize_: number = 22;
  protected accessor solidColor_: string = SOLID_ICON_COLORS[5]!;
  private accessor customIconUrl_: string = '';
  private accessor simpleFailed_: boolean = false;
  private accessor lobeFailed_: boolean = false;
  private accessor faviconFailed_: boolean = false;
  private accessor faviconProbedOk_: boolean = false;

  private titleDirty_: boolean = false;
  private iconTextDirty_: boolean = false;
  private iconModeDirty_: boolean = false;
  private solidColorDirty_: boolean = false;
  private probeTimer_: number = 0;
  private probeSeq_: number = 0;
  private lastProbedUrl_: string = '';
  private probePromise_: Promise<void>|null = null;
  private isSubmitting_: boolean = false;

  override disconnectedCallback() {
    super.disconnectedCallback();
    if (this.probeTimer_) {
      window.clearTimeout(this.probeTimer_);
      this.probeTimer_ = 0;
    }
    sendBrowseokaySitePreview(null);
  }

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    if (changedProperties.has('editNonce') ||
        changedProperties.has('editingIndex') ||
        changedProperties.has('editingChildIndex')) {
      this.syncFromEditingTarget_();
    }
  }

  loadTarget(index: number, sites: BrowseokaySite[], childIndex = -1) {
    this.sites = sites;
    this.editingIndex = index;
    this.editingChildIndex = childIndex;
    this.syncFromEditingTarget_();
  }

  private resolveTargetSite_(): BrowseokaySite|null {
    if (this.editingIndex < 0 || this.editingIndex >= this.sites.length) {
      return null;
    }
    const item = this.sites[this.editingIndex]!;
    if (this.editingChildIndex >= 0 && isSiteFolder(item)) {
      const child = item.children?.[this.editingChildIndex];
      return child || null;
    }
    return isSiteFolder(item) ? null : item;
  }

  private syncFromEditingTarget_() {
    sendBrowseokaySitePreview(null);
    if (this.probeTimer_) {
      window.clearTimeout(this.probeTimer_);
      this.probeTimer_ = 0;
    }
    this.probeSeq_++;
    this.lastProbedUrl_ = '';
    this.probePromise_ = null;
    this.isSubmitting_ = false;
    this.simpleFailed_ = false;
    this.lobeFailed_ = false;
    this.faviconFailed_ = false;
    this.faviconProbedOk_ = false;
    this.urlError_ = '';
    const target = this.resolveTargetSite_();
    if (target) {
      this.urlValue_ = target.url || '';
      this.titleValue_ = target.title || '';
      this.iconMode_ = target.iconMode || 'default';
      this.iconText_ = target.iconText || getSiteGlyphText(target);
      this.iconFontSize_ = target.iconFontSize || 22;
      this.solidColor_ = target.solidColor || SOLID_ICON_COLORS[4]!;
      this.customIconUrl_ = target.customIconUrl || '';
      this.titleDirty_ = Boolean(this.titleValue_.trim());
      this.iconTextDirty_ = Boolean(target.iconText?.trim());
      this.iconModeDirty_ = true;
      this.solidColorDirty_ = Boolean(target.solidColor);
      const normalized = normalizeSiteUrl(target.url || '');
      if (target.iconMode === 'favicon' && normalized) {
        this.faviconProbedOk_ = true;
        this.lastProbedUrl_ = normalized;
      } else if (normalized) {
        this.scheduleFaviconProbe_(normalized, true);
      }
    } else {
      this.urlValue_ = '';
      this.titleValue_ = '';
      this.iconMode_ = 'favicon';
      this.iconText_ = '';
      this.iconFontSize_ = 22;
      this.solidColor_ = SOLID_ICON_COLORS[4]!;
      this.customIconUrl_ = '';
      this.titleDirty_ = false;
      this.iconTextDirty_ = false;
      this.iconModeDirty_ = false;
      this.solidColorDirty_ = false;
    }
  }

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected isEditingExisting_(): boolean {
    return this.resolveTargetSite_() !== null;
  }

  protected canSubmit_(): boolean {
    const normalized = normalizeSiteUrl(this.urlValue_);
    if (!normalized) {
      return false;
    }
    try {
      const parsed = new URL(normalized);
      return Boolean(parsed.hostname);
    } catch {
      return false;
    }
  }

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
  }

  protected getGlyphText_(): string {
    return getSiteGlyphText({
      title: this.titleValue_,
      url: this.urlValue_,
      iconText: this.iconText_,
    });
  }

  protected onHeadingBackButtonClick_() {
    sendBrowseokaySitePreview(null);
    this.fire('back-click');
  }

  private buildDraftSite_(): BrowseokaySite|null {
    const rawUrl = normalizeSiteUrl(this.urlValue_) ||
        this.resolveTargetSite_()?.url || '';
    if (!rawUrl) {
      return null;
    }
    const title = this.titleValue_.trim() || inferSiteTitleFromUrl(rawUrl) ||
        rawUrl;
    const preset = resolveBrandPreset({url: rawUrl});
    return {
      title,
      url: rawUrl,
      iconMode: this.iconMode_,
      solidColor: this.solidColor_,
      iconText: (this.iconText_ || title.slice(0, 2)).trim(),
      iconFontSize: this.iconFontSize_,
      customIconUrl: this.customIconUrl_ || undefined,
      brandKey: preset?.key,
      bg: preset?.bg,
      fg: preset?.fg,
      darkFg: preset?.darkFg,
    };
  }

  private emitLivePreview_() {
    if (!this.isEditingExisting_()) {
      return;
    }
    const draft = this.buildDraftSite_();
    if (!draft) {
      return;
    }
    sendBrowseokaySitePreview({
      index: this.editingIndex,
      childIndex: this.editingChildIndex,
      site: draft,
    });
  }

  private hasCompleteHost_(normalizedUrl: string): boolean {
    try {
      const parsed = new URL(normalizedUrl);
      const host = parsed.hostname.toLowerCase();
      return host === 'localhost' || host.includes('.');
    } catch {
      return false;
    }
  }

  private pickBestFallbackMode_(normalizedUrl: string): IconMode {
    if (resolveLobeIcon(normalizedUrl)) {
      return 'lobe';
    }
    if (resolveBrandPreset({url: normalizedUrl}) ||
        resolveSimpleIcon(normalizedUrl)) {
      return 'default';
    }
    return 'solid';
  }

  private autoPickImmediateIconMode_(normalizedUrl: string) {
    if (!this.solidColorDirty_) {
      this.solidColor_ = getSiteSolidColor(normalizedUrl);
    }
    if (this.iconModeDirty_) {
      return;
    }
    this.iconMode_ = this.faviconProbedOk_
        ? 'favicon'
        : this.pickBestFallbackMode_(normalizedUrl);
    if (this.iconMode_ === 'solid' && !this.iconText_.trim()) {
      this.iconText_ =
          getSiteGlyphText({title: this.titleValue_, url: normalizedUrl});
    }
  }

  private runFaviconProbeNow_(normalizedUrl: string): Promise<void> {
    this.lastProbedUrl_ = normalizedUrl;
    const seq = ++this.probeSeq_;
    const promise = (async () => {
      try {
        const res = await probeBrowseokaySiteFavicon(normalizedUrl);
        if (!this.isConnected || seq !== this.probeSeq_) {
          return;
        }
        this.faviconProbedOk_ = res.ok;
        if (!this.iconModeDirty_) {
          this.iconMode_ = this.faviconProbedOk_
              ? 'favicon'
              : this.pickBestFallbackMode_(normalizedUrl);
          if (this.iconMode_ === 'solid' && !this.iconText_.trim()) {
            this.iconText_ = getSiteGlyphText(
                {title: this.titleValue_, url: normalizedUrl});
          }
        }
        this.emitLivePreview_();
      } catch {
        if (!this.isConnected || seq !== this.probeSeq_) {
          return;
        }
        this.faviconProbedOk_ = false;
        if (!this.iconModeDirty_) {
          this.iconMode_ = this.pickBestFallbackMode_(normalizedUrl);
          if (this.iconMode_ === 'solid' && !this.iconText_.trim()) {
            this.iconText_ = getSiteGlyphText(
                {title: this.titleValue_, url: normalizedUrl});
          }
        }
        this.emitLivePreview_();
      } finally {
        if (seq === this.probeSeq_) {
          this.probePromise_ = null;
        }
      }
    })();
    this.probePromise_ = promise;
    return promise;
  }

  private scheduleFaviconProbe_(rawUrl: string, immediate: boolean) {
    const normalized = normalizeSiteUrl(rawUrl);
    if (!normalized || !this.hasCompleteHost_(normalized)) {
      this.faviconProbedOk_ = false;
      if (this.probeTimer_) {
        window.clearTimeout(this.probeTimer_);
        this.probeTimer_ = 0;
      }
      return;
    }
    if (normalized === this.lastProbedUrl_) {
      return;
    }
    if (this.probeTimer_) {
      window.clearTimeout(this.probeTimer_);
      this.probeTimer_ = 0;
    }
    if (immediate) {
      void this.runFaviconProbeNow_(normalized);
      return;
    }
    this.probeTimer_ = window.setTimeout(() => {
      this.probeTimer_ = 0;
      void this.runFaviconProbeNow_(normalized);
    }, 350);
  }

  protected onUrlInput_(e: Event) {
    this.urlValue_ = (e.target as HTMLInputElement).value;
    this.urlError_ = '';
    this.simpleFailed_ = false;
    this.lobeFailed_ = false;
    this.faviconFailed_ = false;
    this.faviconProbedOk_ = false;
    this.lastProbedUrl_ = '';
    const inferred = inferSiteTitleFromUrl(this.urlValue_);
    if (!this.titleDirty_) {
      this.titleValue_ = inferred;
    }
    if (!this.iconTextDirty_) {
      this.iconText_ = inferred ? inferred.slice(0, 2) : '';
    }
    const normalized = normalizeSiteUrl(this.urlValue_);
    if (normalized && this.hasCompleteHost_(normalized)) {
      this.autoPickImmediateIconMode_(normalized);
      this.scheduleFaviconProbe_(normalized, false);
    } else if (!this.urlValue_.trim() && !this.iconModeDirty_) {
      this.iconMode_ = 'favicon';
    }
    this.emitLivePreview_();
  }

  protected async onUrlBlur_() {
    const normalized = normalizeSiteUrl(this.urlValue_);
    if (!normalized) {
      return;
    }
    this.urlValue_ = normalized;
    const inferred = inferSiteTitleFromUrl(normalized);
    if (!this.titleDirty_ && inferred) {
      this.titleValue_ = inferred;
    }
    this.autoPickImmediateIconMode_(normalized);
    this.scheduleFaviconProbe_(normalized, true);
    if (!this.titleDirty_) {
      try {
        const res = await fetchBrowseokaySiteTitle(normalized);
        if (!this.isConnected) {
          return;
        }
        if (res.ok && res.title && !this.titleDirty_) {
          this.titleValue_ = res.title;
          if (!this.iconTextDirty_) {
            this.iconText_ = res.title.slice(0, 2);
          }
          this.emitLivePreview_();
        }
      } catch {
        // Ignore network errors cleanly.
      }
    }
  }

  protected onTitleInput_(e: Event) {
    this.titleValue_ = (e.target as HTMLInputElement).value;
    this.titleDirty_ = Boolean(this.titleValue_.trim());
    if (!this.iconTextDirty_) {
      this.iconText_ = this.titleValue_.trim().slice(0, 2);
    }
    this.emitLivePreview_();
  }

  protected onModeClick_(e: Event) {
    const mode = (e.currentTarget as HTMLElement).dataset['mode'] as IconMode;
    this.iconModeDirty_ = true;
    this.iconMode_ = mode;
    if (mode === 'solid' && !this.iconText_.trim()) {
      this.iconText_ =
          getSiteGlyphText({title: this.titleValue_, url: this.urlValue_});
    }
    this.emitLivePreview_();
  }

  protected onCustomChoiceClick_() {
    if (this.customIconUrl_ && this.iconMode_ !== 'custom') {
      this.iconModeDirty_ = true;
      this.iconMode_ = 'custom';
      this.emitLivePreview_();
      return;
    }
    this.onUploadClick_();
  }

  protected onUploadClick_() {
    this.shadowRoot.querySelector<HTMLInputElement>('#localIconInput')?.click();
  }

  protected onLocalIconChange_(e: Event) {
    const input = e.target as HTMLInputElement;
    const file = input.files?.[0];
    input.value = '';
    if (!file) {
      return;
    }
    const reader = new FileReader();
    reader.onerror = () => {
      this.urlError_ = '无法读取该图标文件';
    };
    reader.onload = () => {
      const img = new Image();
      img.onerror = () => {
        this.urlError_ = '不支持该图标图片格式';
      };
      img.onload = async () => {
        const size = 128;
        if (!img.width || !img.height) {
          this.urlError_ = '不支持该图标图片格式';
          return;
        }
        const side = Math.min(img.width, img.height);
        const sx = Math.max(0, Math.floor((img.width - side) / 2));
        const sy = Math.max(0, Math.floor((img.height - side) / 2));
        const canvas = document.createElement('canvas');
        canvas.width = size;
        canvas.height = size;
        const ctx = canvas.getContext('2d');
        if (!ctx) {
          return;
        }
        ctx.drawImage(img, sx, sy, side, side, 0, 0, size, size);
        let dataUrl = canvas.toDataURL('image/webp', 0.92);
        if (!dataUrl.startsWith('data:image/webp')) {
          dataUrl = canvas.toDataURL('image/png');
        }
        let storedUrl = dataUrl;
        try {
          const saved = await saveBrowseokayLocalAsset('icon', dataUrl);
          if (saved.ok && saved.url) {
            storedUrl = saved.url;
          }
        } catch {
          // Fall back to dataUrl if asset persistence fails.
        }
        if (!this.isConnected) {
          return;
        }
        this.customIconUrl_ = storedUrl;
        this.iconModeDirty_ = true;
        this.iconMode_ = 'custom';
        this.emitLivePreview_();
      };
      img.src = String(reader.result || '');
    };
    reader.readAsDataURL(file);
  }

  protected onIconTextInput_(e: Event) {
    this.iconText_ = (e.target as HTMLInputElement).value;
    this.iconTextDirty_ = Boolean(this.iconText_.trim());
    this.emitLivePreview_();
  }

  protected onFontSizeDblclick_(e: Event) {
    e.preventDefault();
    (e.currentTarget as HTMLInputElement).value = '22';
    this.iconFontSize_ = 22;
    this.emitLivePreview_();
  }

  protected onFontSizeInput_(e: Event) {
    this.iconFontSize_ = Number((e.target as HTMLInputElement).value);
    this.emitLivePreview_();
  }

  protected onColorClick_(e: Event) {
    const color = (e.currentTarget as HTMLElement).dataset['color'];
    if (color) {
      this.solidColorDirty_ = true;
      this.solidColor_ = color;
      this.emitLivePreview_();
    }
  }

  protected onColorPickerInput_(e: Event) {
    this.solidColorDirty_ = true;
    this.solidColor_ = (e.target as HTMLInputElement).value;
    this.emitLivePreview_();
  }

  protected getCustomIconSrc_(): string {
    return toWebUiImageUrl(this.customIconUrl_);
  }

  protected getPreviewSolidFontSize_(): number {
    const text = this.getGlyphText_();
    const units = Array.from(text).reduce(
        (sum, ch) => sum + (/[\u3000-\u9fff\uf900-\ufaff\uff00-\uffef]/.test(ch) ? 1.85 : 1),
        0);
    const scaled = Math.round(this.iconFontSize_ * (46 / 72));
    const maxFit = Math.floor(38 / Math.max(1, units * 0.56));
    return Math.max(9, Math.min(24, scaled, maxFit));
  }

  protected getPreviewPreset_() {
    return resolveBrandPreset({url: this.urlValue_});
  }

  protected getPreviewSimpleBoxStyle_(): string {
    const preset = this.getPreviewPreset_();
    if (preset) {
      return `background:${preset.bg};color:${preset.fg};`;
    }
    if (!this.simpleFailed_) {
      const si = resolveSimpleIcon(this.urlValue_);
      if (si) {
        return `background:${si.bg};color:${si.fg};`;
      }
    }
    if (!this.urlValue_.trim()) {
      return 'background:var(--bo-muted);color:var(--bo-muted-fg);';
    }
    return `background:${getSiteFallbackGradient(this.urlValue_)};color:#fff;`;
  }

  protected getPreviewSimpleSvgUrl_(): string {
    if (!this.urlValue_.trim() || this.simpleFailed_) {
      return '';
    }
    return resolveSimpleIcon(this.urlValue_)?.svgUrl || '';
  }

  protected getPreviewLobeBoxStyle_(): string {
    if (!this.urlValue_.trim()) {
      return 'background:var(--bo-muted);color:var(--bo-muted-fg);';
    }
    if (this.getPreviewLobeSvgUrl_()) {
      return 'background:#fff;color:#18181b;';
    }
    return `background:${getSiteFallbackGradient(this.urlValue_)};color:#fff;`;
  }

  protected getPreviewLobeSvgUrl_(): string {
    if (!this.urlValue_.trim() || this.lobeFailed_) {
      return '';
    }
    return resolveLobeIcon(this.urlValue_)?.svgUrl || '';
  }

  protected getPreviewSiteFaviconBoxStyle_(): string {
    if (!this.urlValue_.trim()) {
      return 'background:var(--bo-muted);color:var(--bo-muted-fg);';
    }
    if (!this.faviconFailed_ && this.getPreviewSiteFaviconUrl_()) {
      return 'background:#fff;color:#18181b;';
    }
    return `background:${getSiteFallbackGradient(this.urlValue_)};color:#fff;`;
  }

  protected getPreviewSiteFaviconUrl_(): string {
    if (!this.urlValue_.trim() || this.faviconFailed_ ||
        !this.faviconProbedOk_) {
      return '';
    }
    return favicon2Url(this.urlValue_);
  }

  protected onSimpleError_() {
    this.simpleFailed_ = true;
  }

  protected onLobeError_() {
    this.lobeFailed_ = true;
  }

  protected onFaviconError_() {
    this.faviconFailed_ = true;
  }

  protected onFormSubmit_(e: Event) {
    e.preventDefault();
    void this.onConfirmClick_();
  }

  private async onConfirmClick_() {
    if (this.isSubmitting_) {
      return;
    }
    if (!this.canSubmit_()) {
      this.urlError_ = '请输入有效的网站地址';
      return;
    }
    const url = normalizeSiteUrl(this.urlValue_);
    const startIndex = this.editingIndex;
    const startChild = this.editingChildIndex;
    const startNonce = this.editNonce;
    this.isSubmitting_ = true;
    try {
      if (!this.iconModeDirty_) {
        if (this.lastProbedUrl_ !== url) {
          if (this.probeTimer_) {
            window.clearTimeout(this.probeTimer_);
            this.probeTimer_ = 0;
          }
          await this.runFaviconProbeNow_(url);
        } else if (this.probePromise_) {
          await this.probePromise_;
        }
        if (!this.isConnected ||
            this.editingIndex !== startIndex ||
            this.editingChildIndex !== startChild ||
            this.editNonce !== startNonce) {
          return;
        }
      }
      const title = this.titleValue_.trim() || inferSiteTitleFromUrl(url) || url;
      const preset = resolveBrandPreset({url});
      const nextSite: BrowseokaySite = {
        title,
        url,
        iconMode: this.iconMode_,
        solidColor: this.solidColor_,
        iconText: (this.iconText_ || title.slice(0, 2)).trim(),
        iconFontSize: this.iconFontSize_,
        customIconUrl: this.customIconUrl_ || undefined,
        brandKey: preset?.key,
        bg: preset?.bg,
        fg: preset?.fg,
        darkFg: preset?.darkFg,
      };

      const nextSites = [...this.sites];
      const targetItem =
          this.editingIndex >= 0 && this.editingIndex < nextSites.length
              ? nextSites[this.editingIndex]
              : undefined;
      if (this.editingChildIndex >= 0 && targetItem &&
          isSiteFolder(targetItem)) {
        const nextChildren = [...(targetItem.children || [])];
        if (this.editingChildIndex < nextChildren.length) {
          nextChildren[this.editingChildIndex] = nextSite;
          nextSites[this.editingIndex] = {
            ...targetItem,
            children: nextChildren,
          };
        }
      } else if (this.editingIndex >= 0 && this.editingIndex < nextSites.length) {
        nextSites[this.editingIndex] = nextSite;
      } else {
        nextSites.push(nextSite);
      }
      sendBrowseokaySitePreview(null);
      void saveBrowseokayNtpState({sites: nextSites});
      this.onHeadingBackButtonClick_();
    } finally {
      this.isSubmitting_ = false;
    }
  }

  protected getRecommendedSites_(): BrowseokaySite[] {
    const existingHosts = new Set(
        flattenAllSites(this.sites)
            .map(s => extractSiteHostname(s.url))
            .filter(Boolean));
    return RECOMMENDED_SITES.filter(
        s => !existingHosts.has(extractSiteHostname(s.url)));
  }

  protected getRecommendedBadgeStyle_(site: BrowseokaySite): string {
    const preset = resolveBrandPreset(site);
    if (preset) {
      return `background:${preset.bg};color:${preset.fg};`;
    }
    return 'background:#fff;color:#18181b;border:1px solid var(--bo-border);';
  }

  protected getRecommendedFavicon_(site: BrowseokaySite): string {
    return favicon2Url(site.url);
  }

  protected renderRecommendedPresetSvg_(site: BrowseokaySite) {
    return resolveBrandPreset(site)?.renderSvg() || null;
  }

  protected onRecommendedClick_(e: Event) {
    const url = (e.currentTarget as HTMLElement).dataset['url'];
    if (!url) {
      return;
    }
    const target = RECOMMENDED_SITES.find(s => s.url === url);
    if (!target) {
      return;
    }
    const nextSites = [...this.sites, {...target, iconMode: target.iconMode || 'default'}];
    this.sites = nextSites;
    void saveBrowseokayNtpState({sites: nextSites});
  }

  protected onDeleteClick_() {
    if (this.editingIndex < 0 || this.editingIndex >= this.sites.length) {
      return;
    }
    const targetItem = this.sites[this.editingIndex];
    let nextSites: BrowseokaySite[];
    if (this.editingChildIndex >= 0 && targetItem && isSiteFolder(targetItem)) {
      const nextChildren = (targetItem.children || [])
          .filter((_, i) => i !== this.editingChildIndex);
      nextSites = [...this.sites];
      if (nextChildren.length === 0) {
        nextSites.splice(this.editingIndex, 1);
      } else if (nextChildren.length === 1) {
        nextSites.splice(this.editingIndex, 1, nextChildren[0]!);
      } else {
        nextSites[this.editingIndex] = {...targetItem, children: nextChildren};
      }
    } else {
      nextSites = this.sites.filter((_, i) => i !== this.editingIndex);
    }
    void saveBrowseokayNtpState({sites: nextSites});
    this.onHeadingBackButtonClick_();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-site-editor-page': BrowseokaySiteEditorPageElement;
  }
}

customElements.define(
    BrowseokaySiteEditorPageElement.is, BrowseokaySiteEditorPageElement);
