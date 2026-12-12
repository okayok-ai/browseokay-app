// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayNtpConfig, BrowseokayWallpaperItem, OnlineProviderInfo, OnlineWallpaperProvider, WallpaperAutoInterval, WallpaperSource} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, fetchBrowseokayCollections, ONLINE_WALLPAPER_PROVIDERS, pickNextRotationWallpaper, saveBrowseokayLocalAsset, saveBrowseokayNtpState, searchBrowseokayWallpapers, SOLID_AND_GRADIENT_WALLPAPERS, toWebUiImageUrl, trackBrowseokayWallpaperUse, WALLPAPER_COLOR_FILTERS} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_wallpaper_page.html.js';
import {browserProxyFactory} from './customize_chrome.mojom-webui.js';

type BusyAction = '' | 'random';
type ViewMode = 'main' | 'gallery';
type GalleryTab = 'pick' | 'sources';
type PickSubTab =
    'curated' | 'studio' | 'solid' | 'local' | 'recent' | 'favorites';
type ColorBucket =
    'red' | 'orange' | 'yellow' | 'green' | 'teal' | 'blue' | 'purple' |
    'black';

interface PickSubTabInfo {
  id: PickSubTab;
  label: string;
}

interface CuratedTag {
  id: string;
  label: string;
  // Server-side collection ids that belong to this tag (future-proof: the
  // manifest currently ships a single 'curated-5k' collection).
  collections: string[];
  // Lower-case keywords matched as whole words against the item title.
  keywords: string[];
}

interface RotationSourceInfo {
  id: WallpaperSource;
  label: string;
}

const PICK_SUB_TABS: PickSubTabInfo[] = [
  {id: 'curated', label: '5K 精选'},
  {id: 'studio', label: '设计精选'},
  {id: 'solid', label: '纯色'},
  {id: 'local', label: '本地'},
  {id: 'recent', label: '最近'},
  {id: 'favorites', label: '收藏'},
];

const STUDIO_TAGS: CuratedTag[] = [
  {id: 'all', label: '全部', collections: [], keywords: []},
  {id: 'fold', label: '折光', collections: ['studio-fold'], keywords: []},
  {id: 'ribbon', label: '光带', collections: ['studio-ribbon'], keywords: []},
  {id: 'hills', label: '丘陵', collections: ['studio-hills'], keywords: []},
  {id: 'petal', label: '花瓣', collections: ['studio-petal'], keywords: []},
  {id: 'rays', label: '光束', collections: ['studio-rays'], keywords: []},
  {id: 'silk', label: '丝绸', collections: ['studio-silk'], keywords: []},
  {id: 'arc', label: '光弧', collections: ['studio-arc'], keywords: []},
  {id: 'waves', label: '波浪', collections: ['studio-waves'], keywords: []},
  {id: 'land', label: '风景', collections: ['studio-land'], keywords: []},
  {id: 'cosmic', label: '宇宙', collections: ['studio-cosmic'], keywords: []},
  {
    id: 'gradient',
    label: '渐变',
    collections: ['studio-gradient'],
    keywords: [],
  },
];

const ROTATION_SOURCES: RotationSourceInfo[] = [
  {id: 'all', label: '全部'},
  {id: 'curated', label: '5K 精选'},
  {id: 'studio', label: '设计精选'},
  {id: 'solid', label: '纯色渐变'},
  {id: 'favorites', label: '收藏'},
  {id: 'local', label: '本地'},
  {id: 'unsplash', label: 'Unsplash'},
  {id: 'wallhaven', label: 'Wallhaven'},
  {id: 'wikimedia', label: 'Wikimedia'},
];

// Client-side tag filters for the curated 5K manifest. Items carry an English
// title (e.g. "Aerial photography of mountain covered with fog") and a
// collection id, so tags map onto collections plus title keywords.
const CURATED_TAGS: CuratedTag[] = [
  {id: 'all', label: '全部', collections: [], keywords: []},
  {
    id: 'mountain',
    label: '山川',
    collections: ['mountains'],
    keywords: [
      'mountain', 'peak', 'hill', 'glacier', 'dune', 'rock', 'cliff',
      'canyon', 'fuji', 'vestrahorn', 'yosemite', 'moutain',
    ],
  },
  {
    id: 'forest',
    label: '森林',
    collections: ['forest', 'nature'],
    keywords: [
      'forest', 'tree', 'pine', 'leaf', 'leaves', 'leafed', 'plant',
      'grass', 'bamboo', 'field', 'woods',
    ],
  },
  {
    id: 'water',
    label: '水景',
    collections: ['ocean', 'water'],
    keywords: [
      'water', 'lake', 'sea', 'ocean', 'river', 'waterfall', 'waterfalls',
      'beach', 'seashore', 'beachline', 'island', 'coast', 'wave', 'fjord',
      'bay',
    ],
  },
  {
    id: 'sunset',
    label: '日落',
    collections: ['sunset'],
    keywords: ['sunset', 'sunrise', 'golden', 'dusk', 'yellow sky'],
  },
  {
    id: 'night',
    label: '夜空',
    collections: ['night', 'space'],
    keywords: ['night', 'star', 'stars', 'moon', 'milky way', 'galaxy'],
  },
  {
    id: 'mist',
    label: '云雾',
    collections: [],
    keywords: ['fog', 'foggy', 'mist', 'cloud', 'clouds', 'cloudy'],
  },
  {
    id: 'snow',
    label: '雪景',
    collections: ['winter'],
    keywords: ['snow', 'snowy', 'snow-covered', 'snow-capped', 'glacier', 'ice'],
  },
  {
    id: 'aerial',
    label: '航拍',
    collections: [],
    keywords: ['aerial', 'bird', 'drone'],
  },
  {
    id: 'city',
    label: '城市',
    collections: ['city', 'architecture'],
    keywords: [
      'city', 'bridge', 'road', 'highway', 'building', 'buildings', 'house',
      'street', 'san francisco', 'golden gate',
    ],
  },
  {
    id: 'minimal',
    label: '极简',
    collections: ['minimal'],
    keywords: [
      'blurry', 'minimal', 'mug', 'grayscale', 'shallow focus', 'closeup',
      'wall', 'silhouette',
    ],
  },
];

function escapeRegExp(text: string): string {
  return text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

// Buckets a manifest `dominant_color` (#rrggbb) into one of the color dots.
function classifyDominantColor(hex?: string): ColorBucket|null {
  if (!hex || !/^#[0-9a-f]{6}$/i.test(hex)) {
    return null;
  }
  const r = parseInt(hex.slice(1, 3), 16) / 255;
  const g = parseInt(hex.slice(3, 5), 16) / 255;
  const b = parseInt(hex.slice(5, 7), 16) / 255;
  const max = Math.max(r, g, b);
  const min = Math.min(r, g, b);
  const l = (max + min) / 2;
  const d = max - min;
  const s = d === 0 ? 0 : d / (1 - Math.abs(2 * l - 1));
  if (l < 0.06) {
    return 'black';
  }
  if (s < 0.15) {
    return l < 0.4 ? 'black' : null;
  }
  let h = 0;
  if (max === r) {
    h = ((g - b) / d) % 6;
  } else if (max === g) {
    h = (b - r) / d + 2;
  } else {
    h = (r - g) / d + 4;
  }
  h = (h * 60 + 360) % 360;
  if (h < 15 || h >= 330) {
    return 'red';
  }
  if (h < 40) {
    return 'orange';
  }
  if (h < 70) {
    return 'yellow';
  }
  if (h < 160) {
    return 'green';
  }
  if (h < 195) {
    return 'teal';
  }
  if (h < 255) {
    return 'blue';
  }
  return 'purple';
}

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
      catalogLoading_: {type: Boolean},
      catalogError_: {type: String},
      curatedColor_: {type: String},
      curatedTag_: {type: String},
      browseProvider_: {type: String},
      providerQuery_: {type: String},
      providerColor_: {type: String},
      providerTag_: {type: String},
      providerItems_: {type: Array},
      providerLoading_: {type: Boolean},
      providerHasMore_: {type: Boolean},
      providerError_: {type: String},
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
  protected accessor catalogLoading_: boolean = false;
  protected accessor catalogError_: string = '';
  protected accessor curatedColor_: string = '';
  protected accessor curatedTag_: string = 'all';
  // Provider currently browsed in the 「壁纸源」 tab. Purely local UI state:
  // it never writes config.wallpaperSource (the auto-rotation source).
  protected accessor browseProvider_: OnlineWallpaperProvider = 'unsplash';
  protected accessor providerQuery_: string = '';
  protected accessor providerColor_: string = '';
  protected accessor providerTag_: string = 'all';
  protected accessor providerItems_: BrowseokayWallpaperItem[] = [];
  protected accessor providerLoading_: boolean = false;
  private accessor providerHasMore_: boolean = false;
  protected accessor providerError_: string = '';
  protected accessor busyAction_: BusyAction = '';
  protected accessor errorMessage_: string = '';

  private catalogLoaded_: boolean = false;
  private providerLoadedOnce_: boolean = false;
  private providerPage_: number = 1;
  private providerRequestId_: number = 0;
  private scrollObserver_: IntersectionObserver|null = null;
  private observedSentinel_: Element|null = null;

  override connectedCallback() {
    super.connectedCallback();
    void this.ensureCatalogLoaded_();
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    this.teardownScrollObserver_();
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    this.syncScrollObserver_();
  }

  private teardownScrollObserver_() {
    if (this.scrollObserver_) {
      this.scrollObserver_.disconnect();
      this.scrollObserver_ = null;
      this.observedSentinel_ = null;
    }
  }

  private syncScrollObserver_() {
    const sentinel = this.viewMode_ === 'gallery' &&
            this.galleryTab_ === 'sources' && this.showLoadMore_()
        ? this.shadowRoot.querySelector('#providerSentinel')
        : null;
    if (!sentinel) {
      this.teardownScrollObserver_();
      return;
    }
    if (sentinel === this.observedSentinel_ && this.scrollObserver_) {
      return;
    }
    this.teardownScrollObserver_();
    const scrollRoot = this.shadowRoot.querySelector('#galleryScroll');
    this.scrollObserver_ = new IntersectionObserver(
        entries => {
          if (entries.some(e => e.isIntersecting) && !this.providerLoading_ &&
              this.providerHasMore_ && !this.providerError_) {
            void this.loadProviderPage_(true);
          }
        },
        {root: scrollRoot, rootMargin: '260px 0px'});
    this.scrollObserver_.observe(sentinel);
    this.observedSentinel_ = sentinel;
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

  // ---- Main view helpers ----

  // Dim and blur only make sense on real photos (remote or local), not on
  // solid/gradient fills.
  protected isPhotoWallpaper_(): boolean {
    return !!this.wallpaper && this.wallpaper.type !== 'gradient';
  }

  protected getAutoInterval_(): WallpaperAutoInterval {
    return this.config.wallpaperAutoInterval || 'never';
  }

  protected getRotationSources_(): RotationSourceInfo[] {
    return ROTATION_SOURCES;
  }

  private getRotationSource_(): WallpaperSource {
    const src = this.config.wallpaperSource;
    return ROTATION_SOURCES.some(s => s.id === src) ? src : 'curated';
  }

  protected isRotationSourceActive_(id: WallpaperSource): boolean {
    return this.getRotationSource_() === id;
  }

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
  }

  protected getPreviewStyle_(): string {
    if (!this.wallpaper) {
      return '';
    }
    return this.getItemThumbStyle_(this.wallpaper);
  }

  protected isCurrentWallpaperFavorite_(): boolean {
    return Boolean(this.wallpaper && this.isFavorite_(this.wallpaper.id));
  }

  protected getPreviewAttribution_(): string {
    const wp = this.wallpaper;
    if (!wp) {
      return '';
    }
    const raw = (wp.credit || '').trim();
    if (!raw) {
      return '';
    }
    if (wp.id.startsWith('unsplash-')) {
      const author = raw.replace(/\s*[·•-]\s*Unsplash$/i, '').trim() || raw;
      return `Photo by ${author} on Unsplash`;
    }
    return raw;
  }

  protected getItemThumbStyle_(item: BrowseokayWallpaperItem): string {
    if (item.type === 'gradient' && item.css_background) {
      return `background: ${item.css_background}`;
    }
    const u = toWebUiImageUrl(item.local_url || item.thumb_url || item.url);
    return u ? `background-image: url("${u}")` : '';
  }

  // ---- Gallery: 精选壁纸 ----

  protected getPickSubTabs_(): PickSubTabInfo[] {
    return PICK_SUB_TABS;
  }

  protected getColorFilters_() {
    return WALLPAPER_COLOR_FILTERS;
  }

  protected getCuratedTags_(): CuratedTag[] {
    return this.pickSubTab_ === 'studio' ? STUDIO_TAGS : CURATED_TAGS;
  }

  private getCurated5kItems_(): BrowseokayWallpaperItem[] {
    return this.manifestItems_.filter(
        i => i.type === 'image' && !i.id.startsWith('studio-'));
  }

  private getStudioItems_(): BrowseokayWallpaperItem[] {
    return this.manifestItems_.filter(
        i => i.type === 'image' && i.id.startsWith('studio-'));
  }

  private getGradientItems_(): BrowseokayWallpaperItem[] {
    const manifestGrads =
        this.manifestItems_.filter(i => i.type === 'gradient');
    const seen = new Set(manifestGrads.map(i => i.id));
    return [
      ...manifestGrads,
      ...SOLID_AND_GRADIENT_WALLPAPERS.filter(i => !seen.has(i.id)),
    ];
  }

  private matchesCuratedTag_(item: BrowseokayWallpaperItem): boolean {
    const tags = this.getCuratedTags_();
    const tag = tags.find(t => t.id === this.curatedTag_);
    if (!tag || tag.id === 'all') {
      return true;
    }
    if (item.collection && tag.collections.includes(item.collection)) {
      return true;
    }
    const title = (item.title || '').toLowerCase();
    return tag.keywords.some(
        kw => new RegExp(`\\b${escapeRegExp(kw)}(s|es)?\\b`).test(title));
  }

  private getFilteredCuratedItems_(): BrowseokayWallpaperItem[] {
    const pool = this.pickSubTab_ === 'studio' ? this.getStudioItems_() :
                                                 this.getCurated5kItems_();
    return pool.filter(item => {
      if (this.curatedColor_ &&
          classifyDominantColor(item.dominant_color) !== this.curatedColor_) {
        return false;
      }
      return this.matchesCuratedTag_(item);
    });
  }

  private getFavoriteWallpapers_(): BrowseokayWallpaperItem[] {
    return this.config.favoriteWallpapers || [];
  }

  private getRecentWallpapers_(): BrowseokayWallpaperItem[] {
    return this.config.recentWallpapers || [];
  }

  // Items for the shared image grid of the current 精选壁纸 sub-tab.
  protected getPickItems_(): BrowseokayWallpaperItem[] {
    switch (this.pickSubTab_) {
      case 'curated':
      case 'studio':
        return this.getFilteredCuratedItems_();
      case 'solid':
        return this.getGradientItems_();
      case 'recent':
        return this.getRecentWallpapers_();
      case 'favorites':
        return this.getFavoriteWallpapers_();
      default:
        return [];
    }
  }

  // True while the curated manifest is loading or failed, in image tabs.
  protected isCatalogPending_(): boolean {
    return (this.pickSubTab_ === 'curated' || this.pickSubTab_ === 'studio') &&
        (this.catalogLoading_ || !!this.catalogError_);
  }

  protected getPickEmptyText_(): string {
    switch (this.pickSubTab_) {
      case 'curated':
        return this.getCurated5kItems_().length === 0 ? '暂无精选壁纸' :
                                                        '没有符合筛选条件的壁纸';
      case 'studio':
        return this.getStudioItems_().length === 0 ? '暂无设计壁纸' :
                                                     '没有符合筛选条件的壁纸';
      case 'recent':
        return '使用过的壁纸会出现在这里';
      case 'favorites':
        return '暂无收藏，悬停壁纸点击心形即可收藏';
      default:
        return '暂无壁纸';
    }
  }

  protected isFavorite_(id: string): boolean {
    return (this.config.favoriteWallpapers || []).some(w => w.id === id);
  }

  protected isActiveItem_(item: BrowseokayWallpaperItem): boolean {
    return this.wallpaper?.id === item.id;
  }

  // ---- Gallery: 壁纸源 ----

  protected getProviders_(): OnlineProviderInfo[] {
    return ONLINE_WALLPAPER_PROVIDERS;
  }

  protected getBrowseProviderInfo_(): OnlineProviderInfo {
    return ONLINE_WALLPAPER_PROVIDERS.find(p => p.id === this.browseProvider_) ||
        ONLINE_WALLPAPER_PROVIDERS[0]!;
  }

  protected showProviderEmpty_(): boolean {
    return !this.providerLoading_ && !this.providerError_ &&
        this.providerItems_.length === 0;
  }

  protected showLoadMore_(): boolean {
    return !this.providerLoading_ && !this.providerError_ &&
        this.providerHasMore_ && this.providerItems_.length > 0;
  }

  // ---- Data loading ----

  private async ensureCatalogLoaded_() {
    if (this.catalogLoaded_ || this.catalogLoading_) {
      return;
    }
    this.catalogLoading_ = true;
    this.catalogError_ = '';
    try {
      const res = await fetchBrowseokayCollections();
      if (res.ok && res.data) {
        this.manifestItems_ = res.data.items || [];
        this.catalogLoaded_ = true;
      } else {
        this.catalogError_ = res.error || '无法加载精选壁纸库';
      }
    } catch {
      this.catalogError_ = '壁纸服务连接失败';
    } finally {
      this.catalogLoading_ = false;
    }
  }

  private async loadProviderPage_(append: boolean) {
    const requestId = ++this.providerRequestId_;
    const provider = this.getBrowseProviderInfo_();
    const page = append ? this.providerPage_ + 1 : 1;
    const tag = provider.tags.find(t => t.id === this.providerTag_);
    const query = this.providerQuery_.trim() || (tag ? tag.query : '');
    const color = provider.supportsColor ? this.providerColor_ : '';

    this.providerLoading_ = true;
    this.providerError_ = '';
    this.providerLoadedOnce_ = true;
    if (!append) {
      this.providerItems_ = [];
      this.providerHasMore_ = false;
    }
    try {
      const res = await searchBrowseokayWallpapers(
          {source: provider.id, q: query, color, page});
      if (requestId !== this.providerRequestId_) {
        return;
      }
      if (res.ok && res.data) {
        const incoming = res.data.items || [];
        const base = append ? this.providerItems_ : [];
        const seen = new Set(base.map(i => i.id));
        const merged = [...base, ...incoming.filter(i => !seen.has(i.id))];
        this.providerItems_ = merged;
        this.providerPage_ = page;
        const total = res.data.total_hits;
        this.providerHasMore_ = incoming.length > 0 &&
            (typeof total === 'number' ? merged.length < total : true);
      } else {
        this.providerError_ = res.error || '加载在线壁纸失败';
      }
    } catch {
      if (requestId === this.providerRequestId_) {
        this.providerError_ = '壁纸服务连接失败';
      }
    } finally {
      if (requestId === this.providerRequestId_) {
        this.providerLoading_ = false;
      }
    }
  }

  // ---- Applying ----

  private clearChromeNativeBackground_() {
    browserProxyFactory.getInstance().handler.removeBackgroundImage();
  }

  private applyWallpaper_(item: BrowseokayWallpaperItem) {
    this.clearChromeNativeBackground_();
    const isLargeDataUrl =
        !!item.url && item.url.startsWith('data:') && item.url.length > 200000;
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
    // Unsplash download reporting (no-op for other providers).
    trackBrowseokayWallpaperUse(item);
  }

  private findItem_(id: string): BrowseokayWallpaperItem|undefined {
    const pools = [
      this.providerItems_,
      this.getCurated5kItems_(),
      this.getStudioItems_(),
      this.getGradientItems_(),
      this.getFavoriteWallpapers_(),
      this.getRecentWallpapers_(),
    ];
    for (const pool of pools) {
      const found = pool.find(w => w.id === id);
      if (found) {
        return found;
      }
    }
    return undefined;
  }

  // ---- Main view handlers ----

  protected onOpenGalleryClick_() {
    this.viewMode_ = 'gallery';
    this.galleryTab_ = 'pick';
    this.pickSubTab_ = 'curated';
    void this.ensureCatalogLoaded_();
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
      img.onload = async () => {
        const maxDim = 2560;
        let w = img.width;
        let h = img.height;
        if (!w || !h) {
          this.errorMessage_ = '不支持该图片格式或文件已损坏';
          return;
        }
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
        let dataUrl = canvas.toDataURL('image/webp', 0.90);
        if (!dataUrl.startsWith('data:image/webp')) {
          dataUrl = canvas.toDataURL('image/jpeg', 0.88);
        }
        let storedUrl = dataUrl;
        try {
          const saved = await saveBrowseokayLocalAsset('wallpaper', dataUrl);
          if (saved.ok && saved.url) {
            storedUrl = saved.url;
          }
        } catch {
          // Fall back to dataUrl if asset persistence fails.
        }
        if (!this.isConnected) {
          return;
        }
        const localItem: BrowseokayWallpaperItem = {
          id: `local-${Date.now()}`,
          type: 'local',
          title: file.name.replace(/\.[^.]+$/, '') || '本地壁纸',
          credit: '本地图片',
          tone: 'dark',
          url: storedUrl,
          thumb_url: storedUrl,
          local_url: storedUrl.startsWith('chrome://browseokay-asset/')
              ? storedUrl
              : undefined,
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
      const res = await pickNextRotationWallpaper({
        source: this.getRotationSource_(),
        config: this.config,
        currentWallpaper: this.wallpaper,
      });
      if (res.ok && res.item) {
        this.applyWallpaper_(res.item);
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
    // Clearing the wallpaper also turns off automatic rotation, otherwise a
    // new wallpaper would silently come back on the next tick.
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
      const res = await pickNextRotationWallpaper({
        source: this.getRotationSource_(),
        config: this.config,
        currentWallpaper: this.wallpaper,
        daily: isDaily,
      });
      if (res.ok && res.item) {
        this.applyWallpaper_(res.item);
      }
    }
  }

  // The rotation-source chips are the ONLY writer of config.wallpaperSource.
  protected onRotationSourceClick_(e: Event) {
    const source =
        (e.currentTarget as HTMLElement).dataset['source'] as WallpaperSource;
    if (!source || !ROTATION_SOURCES.some(s => s.id === source)) {
      return;
    }
    const nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      wallpaperSource: source,
      localModifiedAt: Date.now(),
    };
    this.config = nextConfig;
    void saveBrowseokayNtpState({config: nextConfig});
  }

  protected onDimDblclick_(e: Event) {
    e.preventDefault();
    (e.currentTarget as HTMLInputElement).value = '18';
    this.dim = 18;
    void saveBrowseokayNtpState({dim: 18});
  }

  protected onBlurDblclick_(e: Event) {
    e.preventDefault();
    (e.currentTarget as HTMLInputElement).value = '0';
    this.blurPx = 0;
    void saveBrowseokayNtpState({blur: 0});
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

  // ---- Gallery handlers ----

  protected onGalleryTabClick_(e: Event) {
    const tab = (e.currentTarget as HTMLElement).dataset['tab'] as GalleryTab;
    this.galleryTab_ = tab;
    this.shadowRoot.querySelector('#galleryScroll')?.scrollTo({top: 0});
    if (tab === 'sources' && !this.providerLoadedOnce_) {
      void this.loadProviderPage_(false);
    } else if (tab === 'pick') {
      void this.ensureCatalogLoaded_();
    }
  }

  protected onPickSubTabClick_(e: Event) {
    const sub = (e.currentTarget as HTMLElement).dataset['sub'] as PickSubTab;
    this.pickSubTab_ = sub;
    this.curatedColor_ = '';
    this.curatedTag_ = 'all';
    this.shadowRoot.querySelector('#galleryScroll')?.scrollTo({top: 0});
  }

  protected onCuratedColorClick_(e: Event) {
    const color = (e.currentTarget as HTMLElement).dataset['color'] || '';
    this.curatedColor_ = this.curatedColor_ === color ? '' : color;
  }

  protected onCuratedTagClick_(e: Event) {
    this.curatedTag_ = (e.currentTarget as HTMLElement).dataset['tag'] || 'all';
  }

  protected onRetryCatalogClick_() {
    void this.ensureCatalogLoaded_();
  }

  protected onProviderClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['provider'] as
        OnlineWallpaperProvider;
    if (!id || !ONLINE_WALLPAPER_PROVIDERS.some(p => p.id === id)) {
      return;
    }
    if (id === this.browseProvider_ && this.providerLoadedOnce_) {
      return;
    }
    this.browseProvider_ = id;
    this.providerTag_ = 'all';
    this.providerColor_ = '';
    this.providerQuery_ = '';
    this.shadowRoot.querySelector('#galleryScroll')?.scrollTo({top: 0});
    void this.loadProviderPage_(false);
  }

  protected onProviderColorClick_(e: Event) {
    const color = (e.currentTarget as HTMLElement).dataset['color'] || '';
    this.providerColor_ = this.providerColor_ === color ? '' : color;
    void this.loadProviderPage_(false);
  }

  protected onProviderTagClick_(e: Event) {
    this.providerTag_ = (e.currentTarget as HTMLElement).dataset['tag'] || 'all';
    this.providerQuery_ = '';
    void this.loadProviderPage_(false);
  }

  protected onProviderSearchInput_(e: Event) {
    this.providerQuery_ = (e.target as HTMLInputElement).value;
  }

  protected onProviderSearchSubmit_(e: Event) {
    e.preventDefault();
    void this.loadProviderPage_(false);
  }

  protected onRetryProviderClick_() {
    // Retry the failed request: append when items are already shown.
    void this.loadProviderPage_(this.providerItems_.length > 0);
  }

  protected onItemClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'];
    if (!id) {
      return;
    }
    const item = this.findItem_(id);
    if (item) {
      this.applyWallpaper_(item);
    }
  }

  protected onItemKeydown_(e: KeyboardEvent) {
    if (e.target !== e.currentTarget) {
      return;
    }
    if (e.key === 'Enter' || e.key === ' ') {
      e.preventDefault();
      this.onItemClick_(e);
    }
  }

  protected onToggleCurrentFavoriteClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const current = this.wallpaper;
    if (!current) {
      return;
    }
    const existing = this.config.favoriteWallpapers || [];
    const nextFavs = existing.some(w => w.id === current.id)
        ? existing.filter(w => w.id !== current.id)
        : [current, ...existing];
    const nextConfig: BrowseokayNtpConfig = {
      ...this.config,
      favoriteWallpapers: nextFavs,
      localModifiedAt: Date.now(),
    };
    this.config = nextConfig;
    void saveBrowseokayNtpState({config: nextConfig});
  }

  protected onToggleFavoriteClick_(e: Event) {
    e.stopPropagation();
    e.preventDefault();
    const id = (e.currentTarget as HTMLElement).dataset['id'];
    if (!id) {
      return;
    }
    const existing = this.config.favoriteWallpapers || [];
    let nextFavs: BrowseokayWallpaperItem[];
    if (existing.some(w => w.id === id)) {
      nextFavs = existing.filter(w => w.id !== id);
    } else {
      const item = this.findItem_(id);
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
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-wallpaper-page': BrowseokayWallpaperPageElement;
  }
}

customElements.define(
    BrowseokayWallpaperPageElement.is, BrowseokayWallpaperPageElement);
