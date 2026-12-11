// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayNtpConfig, BrowseokayWallpaperCollection, BrowseokayWallpaperItem} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, fetchBrowseokayCollections, fetchBrowseokayDailyWallpaper, fetchBrowseokayRandomWallpaper, saveBrowseokayNtpState, searchBrowseokayWallpapers, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_wallpaper_page.html.js';
import {browserProxyFactory} from './customize_chrome.mojom-webui.js';

type BusyAction = ''|'daily'|'random'|'search';

export class BrowseokayWallpaperPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-wallpaper-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      wallpaper: {type: Object},
      config: {type: Object},
      dim: {type: Number},
      blurPx: {type: Number},
      dailyWallpaper: {type: Boolean},
      collections_: {type: Array},
      items_: {type: Array},
      selectedCollectionId_: {type: String},
      searchQuery_: {type: String},
      searchResults_: {type: Array},
      searchEnabled_: {type: Boolean},
      loading_: {type: Boolean},
      busyAction_: {type: String},
      errorMessage_: {type: String},
    };
  }

  accessor wallpaper: BrowseokayWallpaperItem|null = null;
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;
  accessor dim: number = 18;
  accessor blurPx: number = 0;
  accessor dailyWallpaper: boolean = false;

  protected accessor collections_: BrowseokayWallpaperCollection[] = [];
  private accessor items_: BrowseokayWallpaperItem[] = [];
  private accessor selectedCollectionId_: string = '';
  protected accessor searchQuery_: string = '';
  protected accessor searchResults_: BrowseokayWallpaperItem[]|null = null;
  protected accessor searchEnabled_: boolean = true;
  protected accessor loading_: boolean = false;
  protected accessor busyAction_: BusyAction = '';
  protected accessor errorMessage_: string = '';

  private catalogLoaded_: boolean = false;

  override connectedCallback() {
    super.connectedCallback();
    void this.ensureCatalogLoaded_();
  }

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  resetSubView() {
    this.selectedCollectionId_ = '';
    this.searchResults_ = null;
    this.searchQuery_ = '';
    this.errorMessage_ = '';
  }

  protected onHeadingBackButtonClick_() {
    if (this.searchResults_ !== null) {
      this.searchResults_ = null;
      this.searchQuery_ = '';
      return;
    }
    if (this.selectedCollectionId_) {
      this.selectedCollectionId_ = '';
      return;
    }
    this.fire('back-click');
  }

  protected isInGridView_(): boolean {
    return Boolean(this.selectedCollectionId_ || this.searchResults_ !== null);
  }

  protected getHeadingText_(): string {
    if (this.searchResults_ !== null) {
      const q = this.searchQuery_.trim();
      return q ? `搜索「${q}」` : '搜索结果';
    }
    if (this.selectedCollectionId_) {
      const col =
          this.collections_.find(c => c.id === this.selectedCollectionId_);
      return col ? col.name : '精选壁纸';
    }
    return '壁纸';
  }

  protected getDisplayedWallpapers_(): BrowseokayWallpaperItem[] {
    if (this.searchResults_ !== null) {
      return this.searchResults_;
    }
    if (!this.selectedCollectionId_) {
      return [];
    }
    return this.items_.filter(i => i.collection === this.selectedCollectionId_);
  }

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
  }

  private async ensureCatalogLoaded_() {
    if (this.catalogLoaded_ || this.loading_) {
      return;
    }
    this.loading_ = true;
    this.errorMessage_ = '';
    try {
      const res = await fetchBrowseokayCollections();
      if (res.ok && res.data) {
        this.collections_ = res.data.collections || [];
        this.items_ = res.data.items || [];
        this.searchEnabled_ = res.data.search_enabled !== false;
        this.catalogLoaded_ = true;
      } else {
        this.errorMessage_ = res.error || '无法加载壁纸合集';
      }
    } catch {
      this.errorMessage_ = '壁纸服务连接失败';
    } finally {
      this.loading_ = false;
    }
  }

  protected getPreviewStyle_(): string {
    if (!this.wallpaper) {
      return '';
    }
    if (this.wallpaper.type === 'gradient' && this.wallpaper.css_background) {
      return `background: ${this.wallpaper.css_background}`;
    }
    const imgUrl =
        toWebUiImageUrl(this.wallpaper.thumb_url || this.wallpaper.url);
    return imgUrl ? `background-image: url("${imgUrl}")` : '';
  }

  protected getCollectionThumbStyle_(col: BrowseokayWallpaperCollection): string {
    const u = toWebUiImageUrl(col.cover_url);
    if (u) {
      return `background-image: url("${u}")`;
    }
    const first = this.items_.find(i => i.collection === col.id);
    if (!first) {
      return '';
    }
    return this.getItemThumbStyle_(first);
  }

  protected getItemThumbStyle_(item: BrowseokayWallpaperItem): string {
    if (item.type === 'gradient' && item.css_background) {
      return `background: ${item.css_background}`;
    }
    const u = toWebUiImageUrl(item.thumb_url || item.url);
    return u ? `background-image: url("${u}")` : '';
  }

  private clearChromeNativeBackground_() {
    browserProxyFactory.getInstance().handler.removeBackgroundImage();
  }

  protected onUploadClick_() {
    const input =
        this.shadowRoot.querySelector<HTMLInputElement>('#wallpaperFileInput');
    input?.click();
  }

  protected onFileInputChange_(e: Event) {
    const input = e.target as HTMLInputElement;
    const file = input.files?.[0];
    input.value = '';
    if (!file) {
      return;
    }
    this.errorMessage_ = '';
    const reader = new FileReader();
    reader.onerror = () => {
      this.errorMessage_ = '无法读取该图片文件';
    };
    reader.onload = () => {
      const img = new Image();
      img.onerror = () => {
        this.errorMessage_ = '不支持该图片格式或文件已损坏';
      };
      img.onload = () => {
        const maxDim = 1600;
        let w = img.width;
        let h = img.height;
        if (w > maxDim || h > maxDim) {
          const ratio = Math.min(maxDim / w, maxDim / h);
          w = Math.round(w * ratio);
          h = Math.round(h * ratio);
        }
        const canvas = document.createElement('canvas');
        canvas.width = w;
        canvas.height = h;
        const ctx = canvas.getContext('2d');
        if (!ctx) {
          return;
        }
        ctx.drawImage(img, 0, 0, w, h);
        const dataUrl = canvas.toDataURL('image/jpeg', 0.85);
        const localItem: BrowseokayWallpaperItem = {
          id: `local-${Date.now()}`,
          type: 'local',
          title: file.name.replace(/\.[^.]+$/, '') || '本地壁纸',
          credit: '本地图片',
          tone: 'dark',
          url: dataUrl,
          thumb_url: dataUrl,
        };
        this.clearChromeNativeBackground_();
        void saveBrowseokayNtpState({wallpaper: localItem});
      };
      img.src = String(reader.result || '');
    };
    reader.readAsDataURL(file);
  }

  protected async onDailyWallpaperBtnClick_() {
    if (this.busyAction_) {
      return;
    }
    this.busyAction_ = 'daily';
    this.errorMessage_ = '';
    try {
      const res = await fetchBrowseokayDailyWallpaper();
      if (res.ok && res.data?.item) {
        const now = new Date();
        const today = `${now.getFullYear()}-${
            String(now.getMonth() + 1).padStart(2, '0')}-${
            String(now.getDate()).padStart(2, '0')}`;
        this.clearChromeNativeBackground_();
        await saveBrowseokayNtpState({
          wallpaper: res.data.item,
          dailyLastDate: today,
        });
      } else if (res.error) {
        this.errorMessage_ = res.error;
      }
    } catch {
      this.errorMessage_ = '获取今日壁纸失败';
    } finally {
      this.busyAction_ = '';
    }
  }

  protected async onRandomWallpaperClick_() {
    if (this.busyAction_) {
      return;
    }
    this.busyAction_ = 'random';
    this.errorMessage_ = '';
    try {
      const res = await fetchBrowseokayRandomWallpaper();
      if (res.ok && res.data?.item) {
        this.clearChromeNativeBackground_();
        await saveBrowseokayNtpState({wallpaper: res.data.item});
      } else if (res.error) {
        this.errorMessage_ = res.error;
      }
    } catch {
      this.errorMessage_ = '获取随机壁纸失败';
    } finally {
      this.busyAction_ = '';
    }
  }

  protected onClearWallpaperClick_() {
    this.clearChromeNativeBackground_();
    void saveBrowseokayNtpState({wallpaper: null, dailyWallpaper: false});
  }

  protected onDailyToggleChange_(e: Event) {
    const checked = (e.target as CrToggleElement).checked;
    void saveBrowseokayNtpState({dailyWallpaper: checked});
  }

  protected onShowRandomFabChange_(e: Event) {
    const checked = (e.target as CrToggleElement).checked;
    void saveBrowseokayNtpState(
        {config: {...this.config, showRandomFab: checked}});
  }

  protected onDimInput_(e: Event) {
    const dim = Number((e.target as HTMLInputElement).value);
    this.dim = dim;
    void saveBrowseokayNtpState({dim});
  }

  protected onBlurInput_(e: Event) {
    const blur = Number((e.target as HTMLInputElement).value);
    this.blurPx = blur;
    void saveBrowseokayNtpState({blur});
  }

  protected onCollectionClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'] || '';
    if (id) {
      this.searchResults_ = null;
      this.selectedCollectionId_ = id;
    }
  }

  protected onItemClick_(e: Event) {
    const idx = Number((e.currentTarget as HTMLElement).dataset['index']);
    const list = this.getDisplayedWallpapers_();
    const item = list[idx];
    if (item) {
      this.clearChromeNativeBackground_();
      void saveBrowseokayNtpState({wallpaper: item});
    }
  }

  protected onSearchInput_(e: Event) {
    this.searchQuery_ = (e.target as HTMLInputElement).value;
    if (!this.searchQuery_.trim()) {
      this.searchResults_ = null;
    }
  }

  protected async onSearchSubmit_(e: Event) {
    e.preventDefault();
    const q = this.searchQuery_.trim();
    if (!q || this.busyAction_) {
      if (!q) {
        this.searchResults_ = null;
      }
      return;
    }
    this.busyAction_ = 'search';
    this.loading_ = true;
    this.errorMessage_ = '';
    try {
      const res = await searchBrowseokayWallpapers(q);
      if (res.ok && res.data) {
        this.searchResults_ = res.data.items || [];
      } else {
        this.errorMessage_ = res.error || '搜索壁纸失败';
      }
    } catch {
      this.errorMessage_ = '搜索请求失败';
    } finally {
      this.loading_ = false;
      this.busyAction_ = '';
    }
  }

  protected onClearSearchClick_() {
    this.searchQuery_ = '';
    this.searchResults_ = null;
  }

  protected onDownloadClick_() {
    if (!this.wallpaper?.url) {
      return;
    }
    const a = document.createElement('a');
    a.href = this.wallpaper.url;
    a.download = `${this.wallpaper.title || 'browseokay-wallpaper'}.jpg`;
    a.target = '_blank';
    a.click();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-wallpaper-page': BrowseokayWallpaperPageElement;
  }
}

customElements.define(
    BrowseokayWallpaperPageElement.is, BrowseokayWallpaperPageElement);
