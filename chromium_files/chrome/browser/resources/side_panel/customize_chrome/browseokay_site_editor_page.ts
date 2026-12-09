// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokaySite, IconMode} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_SITES, favicon2Url, fetchBrowseokaySiteTitle, getSiteGlyphText, inferSiteTitleFromUrl, normalizeSiteUrl, resolveBrandPreset, saveBrowseokayNtpState, SOLID_ICON_COLORS, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_site_editor_page.html.js';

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
      editNonce: {type: Number},
      urlValue_: {type: String},
      titleValue_: {type: String},
      iconMode_: {type: String},
      iconText_: {type: String},
      iconFontSize_: {type: Number},
      solidColor_: {type: String},
      customIconUrl_: {type: String},
      faviconFailed_: {type: Boolean},
    };
  }

  accessor sites: BrowseokaySite[] = DEFAULT_BO_SITES;
  accessor editingIndex: number = -1;
  accessor editNonce: number = 0;

  protected accessor urlValue_: string = '';
  protected accessor titleValue_: string = '';
  protected accessor iconMode_: IconMode = 'default';
  protected accessor iconText_: string = '';
  protected accessor iconFontSize_: number = 22;
  protected accessor solidColor_: string = SOLID_ICON_COLORS[5]!;
  protected accessor customIconUrl_: string = '';
  protected accessor faviconFailed_: boolean = false;

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    if (changedProperties.has('editNonce') ||
        changedProperties.has('editingIndex')) {
      this.syncFromEditingTarget_();
    }
  }

  loadTarget(index: number, sites: BrowseokaySite[]) {
    this.sites = sites;
    this.editingIndex = index;
    this.syncFromEditingTarget_();
  }

  private syncFromEditingTarget_() {
    this.faviconFailed_ = false;
    if (this.editingIndex >= 0 && this.editingIndex < this.sites.length) {
      const target = this.sites[this.editingIndex]!;
      this.urlValue_ = target.url || '';
      this.titleValue_ = target.title || '';
      this.iconMode_ = target.iconMode || 'default';
      this.iconText_ = target.iconText || getSiteGlyphText(target);
      this.iconFontSize_ = target.iconFontSize || 22;
      this.solidColor_ = target.solidColor || SOLID_ICON_COLORS[4]!;
      this.customIconUrl_ = target.customIconUrl || '';
    } else {
      this.urlValue_ = '';
      this.titleValue_ = '';
      this.iconMode_ = 'default';
      this.iconText_ = '';
      this.iconFontSize_ = 22;
      this.solidColor_ = SOLID_ICON_COLORS[4]!;
      this.customIconUrl_ = '';
    }
  }

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected isEditingExisting_(): boolean {
    return this.editingIndex >= 0 && this.editingIndex < this.sites.length;
  }

  protected getGlyphText_(): string {
    return getSiteGlyphText({
      title: this.titleValue_,
      url: this.urlValue_,
      iconText: this.iconText_,
    });
  }

  protected onHeadingBackButtonClick_() {
    this.fire('back-click');
  }

  protected onUrlInput_(e: Event) {
    this.urlValue_ = (e.target as HTMLInputElement).value;
    this.faviconFailed_ = false;
    const inferred = inferSiteTitleFromUrl(this.urlValue_);
    if (!this.titleValue_.trim() && inferred) {
      this.titleValue_ = inferred;
    }
    if (!this.iconText_.trim()) {
      this.iconText_ = (inferred || '网').slice(0, 2);
    }
  }

  protected async onUrlBlur_() {
    const normalized = normalizeSiteUrl(this.urlValue_);
    if (!normalized) {
      return;
    }
    this.urlValue_ = normalized;
    if (!this.titleValue_.trim()) {
      const inferred = inferSiteTitleFromUrl(normalized);
      if (inferred) {
        this.titleValue_ = inferred;
      }
      try {
        const res = await fetchBrowseokaySiteTitle(normalized);
        if (res.ok && res.title) {
          this.titleValue_ = res.title;
          if (!this.iconText_.trim()) {
            this.iconText_ = res.title.slice(0, 2);
          }
        }
      } catch {
        // Ignore network errors cleanly.
      }
    }
  }

  protected onTitleInput_(e: Event) {
    this.titleValue_ = (e.target as HTMLInputElement).value;
  }

  protected onModeClick_(e: Event) {
    const mode = (e.currentTarget as HTMLElement).dataset['mode'] as IconMode;
    this.iconMode_ = mode;
    if (mode === 'solid' && !this.iconText_.trim()) {
      this.iconText_ =
          getSiteGlyphText({title: this.titleValue_, url: this.urlValue_});
    }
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
    reader.onload = () => {
      const img = new Image();
      img.onload = () => {
        const size = 128;
        const canvas = document.createElement('canvas');
        canvas.width = size;
        canvas.height = size;
        const ctx = canvas.getContext('2d');
        if (!ctx) {
          return;
        }
        ctx.drawImage(img, 0, 0, size, size);
        this.customIconUrl_ = canvas.toDataURL('image/png');
        this.iconMode_ = 'custom';
      };
      img.src = String(reader.result || '');
    };
    reader.readAsDataURL(file);
  }

  protected onIconTextInput_(e: Event) {
    this.iconText_ = (e.target as HTMLInputElement).value;
  }

  protected onFontSizeInput_(e: Event) {
    this.iconFontSize_ = Number((e.target as HTMLInputElement).value);
  }

  protected onColorClick_(e: Event) {
    const color = (e.currentTarget as HTMLElement).dataset['color'];
    if (color) {
      this.solidColor_ = color;
    }
  }

  protected onColorPickerInput_(e: Event) {
    this.solidColor_ = (e.target as HTMLInputElement).value;
  }

  protected getCustomIconSrc_(): string {
    return toWebUiImageUrl(this.customIconUrl_);
  }

  protected getPreviewPreset_() {
    return resolveBrandPreset({url: this.urlValue_});
  }

  protected getPreviewFavicon_(): string {
    return this.urlValue_.trim() ? favicon2Url(this.urlValue_) : '';
  }

  protected onFaviconError_() {
    this.faviconFailed_ = true;
  }

  protected onConfirmClick_() {
    const url = normalizeSiteUrl(this.urlValue_);
    if (!url) {
      return;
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
    if (this.editingIndex >= 0 && this.editingIndex < nextSites.length) {
      nextSites[this.editingIndex] = nextSite;
    } else {
      nextSites.push(nextSite);
    }
    void saveBrowseokayNtpState({sites: nextSites});
    this.onHeadingBackButtonClick_();
  }

  protected onDeleteClick_() {
    if (this.editingIndex < 0 || this.editingIndex >= this.sites.length) {
      return;
    }
    const nextSites = this.sites.filter((_, i) => i !== this.editingIndex);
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
