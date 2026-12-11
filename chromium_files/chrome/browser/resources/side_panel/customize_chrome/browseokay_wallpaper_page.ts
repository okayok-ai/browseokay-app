// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayNtpConfig, BrowseokayWallpaperItem, BrowseokayWallpaperSourceInfo, WallpaperAutoInterval, WallpaperSource} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, fetchBrowseokayCollections, fetchBrowseokayDailyWallpaper, fetchBrowseokayRandomWallpaper, saveBrowseokayNtpState, searchBrowseokayWallpapers, SOLID_AND_GRADIENT_WALLPAPERS, toWebUiImageUrl, WALLPAPER_COLOR_FILTERS, WALLPAPER_TAG_FILTERS} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_wallpaper_page.html.js';
import {browserProxyFactory} from './customize_chrome.mojom-webui.js';

type BusyAction = '' | 'daily' | 'random' | 'search';
type ViewMode = 'main' | 'gallery';
type GalleryTab = 'pick' | 'sources';
type PickSubTab = 'curated' | 'gradients' | 'local' | 'library';

const FALLBACK_SOURCES: BrowseokayWallpaperSourceInfo[] = [
  {
    id: 'all',
    name: '全部精选',
    description: '5K 精选与 Unsplash 联合浏览',
    enabled: true,
  },
  {
    id: 'curated',
    name: '5K 精选',
    description: '自有 R2 极速 5K 超清摄影壁纸库',
    enabled: true,
  },
  {
    id: 'unsplash',
    name: 'Unsplash',
    description: '全球高品质摄影壁纸库',
    enabled: true,
  },
  {
    id: 'pixabay',
    name: 'Pixabay',
    description: '免费高清摄影与插画壁纸库',
    enabled: false,
  },
];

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
      viewMode_: {type: String},
      galleryTab_: {type: String},
      pickSubTab_: {type: String},
      manifestItems_: {type: Array},
      sources_: {type: Array},
      cloudItems_: {type: Array},
      selectedColor_: {type: String},
      selectedTag_: {type: String},
      searchQuery_: {type: String},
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

  protected accessor viewMode_: ViewMode = 'main';
  protected accessor galleryTab_: GalleryTab = 'pick';
  protected accessor pickSubTab_: PickSubTab = 'curated';
  private accessor manifestItems_: BrowseokayWallpaperItem[] = [];
  private accessor sources_: BrowseokayWallpaperSourceInfo[] = FALLBACK_SOURCES;
  private accessor cloudItems_: BrowseokayWallpaperItem[] = [];
  protected accessor selectedColor_: string = '';
  protected accessor selectedTag_: string = 'all';
  protected accessor searchQuery_: string = '';
  protected accessor loading_: boolean = false;
  protected accessor busyAction_: BusyAction = '';
  protected accessor errorMessage_: string = '';

  private catalogLoaded_: boolean = false;
  private sourcesLoadedOnce_: boolean = false;

  override connectedCallback() {
    super.connectedCallback();
    void this.ensureCatalogLoaded_();
  }

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  resetSubView() {
    this.viewMode_ = 'main';
    this.errorMessage_ = '';
  }

  protected onHeadingBackButtonClick_() {
    if (this.viewMode_ === 'gallery') {
      this.viewMode_ = 'main';
      this.errorMessage_ = '';
      return;
    }
    this.fire('back-click');
  }

  protected getColorFilters_() {
    return WALLPAPER_COLOR_FILTERS;
  }

  protected getTagFilters_() {
    return WALLPAPER_TAG_FILTERS;
  }

  protected getAvailableSources_(): BrowseokayWallpaperSourceInfo[] {
    return this.sources_.filter(s => s.enabled || s.id === 'all' || s.id === 'curated');
  }

  protected getCurated5kItems_(): BrowseokayWallpaperItem[] {
    return this.manifestItems_.filter(i => i.type === 'image');
  }

  protected getGradientItems_(): BrowseokayWallpaperItem[] {
    const manifestGrads =
        this.manifestItems_.filter(i => i.type === 'gradient');
    const seen = new Set(manifestGrads.map(i => i.id));
    return [
      ...manifestGrads,
      ...SOLID_AND_GRADIENT_WALLPAPERS.filter(i => !seen.has(i.id)),
    ];
  }

  protected getSourceBrowseItems_(): BrowseokayWallpaperItem[] {
    if (this.cloudItems_.length > 0) {
      return this.cloudItems_;
    }
    if ((this.config.wallpaperSource === 'curated' ||
         this.config.wallpaperSource === 'all') &&
        !this.searchQuery_.trim() && !this.selectedColor_ &&
        this.selectedTag_ === 'all') {
      return this.getCurated5kItems_();
    }
    return [];
  }

  protected getFavoriteWallpapers_(): BrowseokayWallpaperItem[] {
    return this.config.favoriteWallpapers || [];
  }

  protected getRecentWallpapers_(): BrowseokayWallpaperItem[] {
    return this.config.recentWallpapers || [];
  }

  protected isFavorite_(id: string): boolean {
    return (this.config.favoriteWallpapers || []).some(w => w.id === id);
  }

  protected is5kWallpaper_(item: BrowseokayWallpaperItem): boolean {
    return item.id.startsWith('5k-');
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
        this.manifestItems_ = res.data.items || [];
        const serverSources = res.data.sources || [];
        this.sources_ = FALLBACK_SOURCES.map(fallback => {
          const match = serverSources.find(s => s.id === fallback.id);
          if (match) {
            return match;
          }
          if (fallback.id === 'unsplash') {
            return {
              ...fallback,
              enabled: Boolean(res.data?.unsplash_enabled),
            };
          }
          if (fallback.id === 'pixabay') {
            return {
              ...fallback,
              enabled: Boolean(res.data?.pixabay_enabled),
            };
          }
          return fallback;
        });
        this.catalogLoaded_ = true;
      } else {
        this.errorMessage_ = res.error || '无法加载精选壁纸库';
      }
    } catch {
      this.errorMessage_ = '壁纸服务连接失败';
    } finally {
      this.loading_ = false;
    }
  }

  private async loadSourceWallpapers_() {
    const source: WallpaperSource = this.config.wallpaperSource || 'all';
    if (source === 'curated' && !this.searchQuery_.trim() &&
        !this.selectedColor_ && this.selectedTag_ === 'all') {
      await this.ensureCatalogLoaded_();
      this.cloudItems_ = this.getCurated5kItems_();
      this.sourcesLoadedOnce_ = true;
      return;
    }

    this.busyAction_ = 'search';
    this.errorMessage_ = '';
    this.sourcesLoadedOnce_ = true;

    const tagObj = WALLPAPER_TAG_FILTERS.find(t => t.id === this.selectedTag_);
    const typedQuery = this.searchQuery_.trim();
    const effectiveQuery = typedQuery || (tagObj ? tagObj.query : '');

    try {
      const res = await searchBrowseokayWallpapers({
        q: effectiveQuery,
        source,
        color: this.selectedColor_,
      });
      if (res.ok && res.data) {
        this.cloudItems_ = res.data.items || [];
      } else {
        this.errorMessage_ = res.error || '加载在线壁纸失败';
      }
    } catch {
      this.errorMessage_ = '壁纸搜索请求失败';
    } finally {
      this.busyAction_ = '';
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

  private applyWallpaper_(item: BrowseokayWallpaperItem) {
    this.clearChromeNativeBackground_();
    const isLargeDataUrl =
        Boolean(item.url && item.url.startsWith('data:') &&
                item.url.length > 200000);
    let nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      localModifiedAt: Date.now(),
    };
    if (!isLargeDataUrl) {
      const prevRecent = this.config.recentWallpapers || [];
      const nextRecent =
          [item, ...prevRecent.filter(w => w.id !== item.id)].slice(0, 18);
      nextConfig = {...nextConfig, recentWallpapers: nextRecent};
    }
    this.config = nextConfig;
    void saveBrowseokayNtpState({wallpaper: item, config: nextConfig});
  }

  protected onOpenGalleryClick_() {
    this.viewMode_ = 'gallery';
    this.galleryTab_ = 'pick';
    this.pickSubTab_ = 'curated';
    void this.ensureCatalogLoaded_();
  }

  protected onGalleryTabClick_(e: Event) {
    const tab = (e.currentTarget as HTMLElement).dataset['tab'] as GalleryTab;
    this.galleryTab_ = tab;
    if (tab === 'sources' && !this.sourcesLoadedOnce_) {
      void this.loadSourceWallpapers_();
    }
  }

  protected onPickSubTabClick_(e: Event) {
    const sub = (e.currentTarget as HTMLElement).dataset['sub'] as PickSubTab;
    this.pickSubTab_ = sub;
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
        const maxDim = 2560;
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
        const dataUrl = canvas.toDataURL('image/jpeg', 0.88);
        const localItem: BrowseokayWallpaperItem = {
          id: `local-${Date.now()}`,
          type: 'local',
          title: file.name.replace(/\.[^.]+$/, '') || '本地壁纸',
          credit: '本地图片',
          tone: 'dark',
          url: dataUrl,
          thumb_url: dataUrl,
        };
        this.applyWallpaper_(localItem);
      };
      img.src = String(reader.result || '');
    };
    reader.readAsDataURL(file);
  }

  protected async onRandomWallpaperClick_() {
    if (this.busyAction_) {
      return;
    }
    this.busyAction_ = 'random';
    this.errorMessage_ = '';
    try {
      const res = await fetchBrowseokayRandomWallpaper({
        source: this.config.wallpaperSource || 'all',
        exclude: this.wallpaper?.id,
      });
      if (res.ok && res.data?.item) {
        this.applyWallpaper_(res.data.item);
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
    const nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      wallpaperAutoInterval: 'never',
      localModifiedAt: Date.now(),
    };
    this.config = nextConfig;
    void saveBrowseokayNtpState({
      wallpaper: null,
      dailyWallpaper: false,
      config: nextConfig,
    });
  }

  protected async onAutoIntervalClick_(e: Event) {
    const interval = (e.currentTarget as HTMLElement).dataset['interval'] as
        WallpaperAutoInterval;
    if (!interval) {
      return;
    }
    const isDaily = interval === 'daily';
    const nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      wallpaperAutoInterval: interval,
      wallpaperLastRotatedAt: Date.now(),
      localModifiedAt: Date.now(),
    };
    this.config = nextConfig;
    await saveBrowseokayNtpState({
      dailyWallpaper: isDaily,
      config: nextConfig,
    });
    if (interval !== 'never' && !this.wallpaper) {
      const res = isDaily
          ? await fetchBrowseokayDailyWallpaper(
                this.config.wallpaperSource || 'all')
          : await fetchBrowseokayRandomWallpaper({
                source: this.config.wallpaperSource || 'all',
              });
      if (res.ok && res.data?.item) {
        this.applyWallpaper_(res.data.item);
      }
    }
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

  protected onItemClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'];
    if (!id) {
      return;
    }
    const allPools = [
      ...this.getCurated5kItems_(),
      ...this.getSourceBrowseItems_(),
      ...this.getGradientItems_(),
      ...this.getFavoriteWallpapers_(),
      ...this.getRecentWallpapers_(),
    ];
    const item = allPools.find(w => w.id === id);
    if (item) {
      this.applyWallpaper_(item);
    }
  }

  protected onToggleFavoriteClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const id = (e.currentTarget as HTMLElement).dataset['id'];
    if (!id) {
      return;
    }
    const existing = this.config.favoriteWallpapers || [];
    const isFav = existing.some(w => w.id === id);
    let nextFavs: BrowseokayWallpaperItem[];
    if (isFav) {
      nextFavs = existing.filter(w => w.id !== id);
    } else {
      const allPools = [
        ...this.getCurated5kItems_(),
        ...this.getSourceBrowseItems_(),
        ...this.getGradientItems_(),
        ...this.getRecentWallpapers_(),
      ];
      const item = allPools.find(w => w.id === id);
      if (!item) {
        return;
      }
      nextFavs = [item, ...existing];
    }
    const nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      favoriteWallpapers: nextFavs,
      localModifiedAt: Date.now(),
    };
    this.config = nextConfig;
    void saveBrowseokayNtpState({config: nextConfig});
  }

  protected onColorClick_(e: Event) {
    const color = (e.currentTarget as HTMLElement).dataset['color'] || '';
    this.selectedColor_ = this.selectedColor_ === color ? '' : color;
    void this.loadSourceWallpapers_();
  }

  protected onClearColorClick_() {
    this.selectedColor_ = '';
    void this.loadSourceWallpapers_();
  }

  protected onTagClick_(e: Event) {
    const tag = (e.currentTarget as HTMLElement).dataset['tag'] || 'all';
    this.selectedTag_ = tag;
    void this.loadSourceWallpapers_();
  }

  protected onSearchInput_(e: Event) {
    this.searchQuery_ = (e.target as HTMLInputElement).value;
  }

  protected onSearchSubmit_(e: Event) {
    e.preventDefault();
    void this.loadSourceWallpapers_();
  }

  protected onSourceClick_(e: Event) {
    const sourceId =
        (e.currentTarget as HTMLElement).dataset['source'] as WallpaperSource;
    if (!sourceId) {
      return;
    }
    const nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      wallpaperSource: sourceId,
      localModifiedAt: Date.now(),
    };
    this.config = nextConfig;
    this.cloudItems_ = [];
    void saveBrowseokayNtpState({config: nextConfig});
    if (this.viewMode_ === 'gallery' && this.galleryTab_ === 'sources') {
      void this.loadSourceWallpapers_();
    }
  }

  protected onDownloadClick_() {
    if (!this.wallpaper?.url) {
      return;
    }
    const a = document.createElement('a');
    a.href = this.wallpaper.url;
    a.download = `${this.wallpaper.title || 'browseokay-wallpaper'}.webp`;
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
