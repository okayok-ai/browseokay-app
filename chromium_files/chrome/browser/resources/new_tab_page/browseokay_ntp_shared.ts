// Copyright 2026 Okayok AI

// eslint-disable-next-line no-restricted-imports
import {addWebUiListener, removeWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';
import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {TemplateResult} from 'chrome://resources/lit/v3_0/lit.rollup.js';

export type HeaderMode = 'logo' | 'clock' | 'hidden';
export type HeaderTimeFormat = 'auto' | '24h' | '12h';
export type ShortcutMode = 'custom' | 'top';
export type IconDensity = 'compact' | 'normal' | 'relaxed';
export type IconStyle = 'original' | 'dark' | 'tinted';
export type IconMode = 'default' | 'lobe' | 'favicon' | 'mono' | 'solid' | 'custom';
export type WallpaperSource = 'all' | 'curated' | 'studio' | 'solid' |
    'favorites' | 'local' | 'unsplash' | 'pixabay' | 'wallhaven' | 'nasa' |
    'wikimedia';
// Online third-party providers browsable in the 「壁纸源」 tab (never Bing,
// never the curated set).
export type OnlineWallpaperProvider = 'unsplash' | 'wallhaven' | 'wikimedia';
// Search engine used by the Browseokay NTP search box only. 'default' follows
// the browser's default search provider; other values never touch Chrome's
// global default search engine setting.
export type SearchEngineId =
    'default' | 'google' | 'bing' | 'baidu' | 'duckduckgo' | 'perplexity';
export type IconSizePreset = 'small' | 'medium' | 'large';
export type PageAnimation = 'slide' | 'bounce' | 'fade';
export type WallpaperAutoInterval = 'never' | 'hourly' | 'daily' | 'weekly';

export interface BrowseokayWallpaperItem {
  id: string;
  collection?: string;
  type: 'image' | 'gradient' | 'local';
  title: string;
  credit?: string;
  tone?: 'dark' | 'light';
  dominant_color?: string;
  url?: string;
  thumb_url?: string;
  local_url?: string;
  css_background?: string;
  source_page_url?: string;
}

export interface BrowseokayWallpaperCollection {
  id: string;
  name: string;
  cover_url?: string;
}

export interface BrowseokayWallpaperSourceInfo {
  id: WallpaperSource;
  name: string;
  description: string;
  enabled: boolean;
}

export interface BrowseokaySite {
  type?: 'site' | 'folder';
  id?: string;
  children?: BrowseokaySite[];
  title: string;
  url: string;
  iconMode?: IconMode;
  solidColor?: string;
  iconText?: string;
  iconFontSize?: number;
  bg?: string;
  fg?: string;
  darkFg?: string;
  customIconUrl?: string;
  brandKey?: string;
}

export interface BrowseokayNtpConfig {
  headerMode: HeaderMode;
  showSearchbox: boolean;
  searchSize: number;
  searchRadius: number;
  searchOpacity: number;
  showOneGoogleBar: boolean;
  showCards: boolean;
  showRandomFab: boolean;
  showShortcuts: boolean;
  shortcutMode: ShortcutMode;
  openSiteNewTab: boolean;
  gridWidthPct: number;
  gridColGap: number;
  gridRowGap: number;
  iconDensity: IconDensity;
  iconStyle: IconStyle;
  iconRadius: number;
  iconSize: number;
  iconOpacity: number;
  iconShadow: boolean;
  hideIconLabel: boolean;
  wallpaperSource: WallpaperSource;
  favoriteWallpapers: BrowseokayWallpaperItem[];
  recentWallpapers: BrowseokayWallpaperItem[];
  iconLaunchAnim: boolean;
  labelShadow: boolean;
  labelSize: number;
  labelColor: string;
  pageAnimation: PageAnimation;
  pageLoop: boolean;
  keepSearchText: boolean;
  hideSearchButtons: boolean;
  showVoiceSearch: boolean;
  showLensSearch: boolean;
  wallpaperAutoInterval: WallpaperAutoInterval;
  wallpaperLastRotatedAt: number;
  openSearchNewTab: boolean;
  desktopZoom: number;
  showPageArrows: boolean;
  cloudSyncEnabled: boolean;
  lastSyncVersion: number;
  lastSyncAt: string;
  localModifiedAt: number;
  lastSyncedLocalModifiedAt: number;
  showHeader: boolean;
  headerTimeFormat: HeaderTimeFormat;
  headerShowSeconds: boolean;
  headerShowDate: boolean;
  headerShowWeekday: boolean;
  headerSubtitle: string;
  headerSize: number;
  headerOpacity: number;
  headerColor: string;
  headerShadow: boolean;
  searchEngine: SearchEngineId;
  showCornerButton: boolean;
}

export interface BrowseokaySitePreview {
  index: number;
  childIndex: number;
  site: BrowseokaySite;
}

export interface BrowseokayAccountStatus {
  ok?: boolean;
  signedIn: boolean;
  busy?: boolean;
  userId?: string;
  name?: string;
  email?: string;
  avatarUrl?: string;
  avatarData?: string;
  plan?: string;
  error?: string;
}

export interface BrowseokayCloudStateRecord {
  exists?: boolean;
  version: number;
  updated_at?: string;
  payload?: BrowseokaySyncPayload;
}

export interface BrowseokaySyncPayload {
  wallpaper: BrowseokayWallpaperItem | null;
  dim: number;
  blur: number;
  minimalMode: boolean;
  showClock: boolean;
  dailyWallpaper: boolean;
  dailyLastDate: string;
  config: Partial<BrowseokayNtpConfig>;
  sites: BrowseokaySite[];
}

export interface BrowseokayPendingAction {
  action: 'edit-site' | 'add-site' | 'overview';
  index?: number;
  childIndex?: number;
  nonce?: number;
}

export interface BrowseokayNtpState {
  wallpaper: BrowseokayWallpaperItem | null;
  config?: Partial<BrowseokayNtpConfig> | null;
  sites?: BrowseokaySite[] | null;
  pendingAction?: BrowseokayPendingAction | null;
  dim: number;
  blur: number;
  minimalMode: boolean;
  showClock: boolean;
  dailyWallpaper: boolean;
  dailyLastDate: string;
}

export const SOLID_ICON_COLORS = [
  '#ef4444',
  '#f97316',
  '#facc15',
  '#22c55e',
  '#14b8a6',
  '#2563eb',
  '#6366f1',
  '#ec4899',
];

export const LABEL_COLOR_PRESETS = [
  '',
  '#ffffff',
  '#18181b',
  '#e05a47',
  '#e69d2e',
  '#f5dc52',
  '#6ab05a',
  '#53b6c9',
  '#4b96eb',
  '#6b4fc4',
];

export interface GridDensityPreset {
  id: 'compact' | 'standard' | 'spacious';
  label: string;
  iconSize: number;
  gridColGap: number;
  gridRowGap: number;
  gridWidthPct: number;
}

export const GRID_DENSITY_PRESETS: GridDensityPreset[] = [
  {
    id: 'compact',
    label: '紧凑',
    iconSize: 60,
    gridColGap: 24,
    gridRowGap: 24,
    gridWidthPct: 88,
  },
  {
    id: 'standard',
    label: '标准',
    iconSize: 72,
    gridColGap: 36,
    gridRowGap: 36,
    gridWidthPct: 84,
  },
  {
    id: 'spacious',
    label: '宽松',
    iconSize: 84,
    gridColGap: 48,
    gridRowGap: 48,
    gridWidthPct: 78,
  },
];

export const WALLPAPER_COLOR_FILTERS = [
  {id: 'red', label: '红', hex: '#d9483b'},
  {id: 'orange', label: '橙', hex: '#e57c23'},
  {id: 'yellow', label: '黄', hex: '#e8b931'},
  {id: 'green', label: '绿', hex: '#3e8e5a'},
  {id: 'teal', label: '青', hex: '#2c8c8c'},
  {id: 'blue', label: '蓝', hex: '#2c6bd6'},
  {id: 'purple', label: '紫', hex: '#7b5cd6'},
  {id: 'black', label: '深黑', hex: '#23262d'},
];

export const WALLPAPER_TAG_FILTERS = [
  {id: 'all', label: '全部', query: ''},
  {id: 'nature', label: '自然', query: 'nature landscape'},
  {id: 'minimal', label: '极简', query: 'minimalist'},
  {id: 'architecture', label: '建筑', query: 'architecture'},
  {id: 'ocean', label: '海洋', query: 'ocean sea'},
  {id: 'night', label: '夜空', query: 'night sky stars'},
  {id: 'art', label: '艺术', query: 'abstract art'},
  {id: 'street', label: '街头', query: 'urban street'},
];

export interface OnlineProviderInfo {
  id: OnlineWallpaperProvider;
  name: string;
  description: string;
  supportsColor: boolean;
  tags: Array<{id: string, label: string, query: string}>;
}

export const ONLINE_WALLPAPER_PROVIDERS: OnlineProviderInfo[] = [
  {
    id: 'unsplash',
    name: 'Unsplash',
    description: '全球高品质摄影',
    supportsColor: true,
    tags: WALLPAPER_TAG_FILTERS,
  },
  {
    id: 'wallhaven',
    name: 'Wallhaven',
    description: '2K/4K 桌面壁纸',
    supportsColor: true,
    tags: WALLPAPER_TAG_FILTERS,
  },
  {
    id: 'wikimedia',
    name: 'Wikimedia',
    description: '维基共享特色图片',
    supportsColor: false,
    tags: [
      {id: 'all', label: '全部', query: ''},
      {id: 'mountain', label: '山川', query: 'mountain'},
      {id: 'ocean', label: '海洋', query: 'sea coast'},
      {id: 'architecture', label: '建筑', query: 'architecture'},
      {id: 'city', label: '城市', query: 'city skyline'},
      {id: 'forest', label: '森林', query: 'forest'},
    ],
  },
];

export interface SearchEngineInfo {
  id: SearchEngineId;
  name: string;
  // `%s` is replaced by the URL-encoded query. Empty for 'default'.
  searchUrl: string;
}

export const SEARCH_ENGINES: SearchEngineInfo[] = [
  {id: 'default', name: '浏览器默认', searchUrl: ''},
  {id: 'google', name: 'Google', searchUrl: 'https://www.google.com/search?q=%s'},
  {id: 'bing', name: 'Bing', searchUrl: 'https://www.bing.com/search?q=%s'},
  {id: 'baidu', name: '百度', searchUrl: 'https://www.baidu.com/s?wd=%s'},
  {
    id: 'duckduckgo',
    name: 'DuckDuckGo',
    searchUrl: 'https://duckduckgo.com/?q=%s',
  },
  {
    id: 'perplexity',
    name: 'Perplexity',
    searchUrl: 'https://www.perplexity.ai/search?q=%s',
  },
];

export function getSearchEngine(id?: SearchEngineId): SearchEngineInfo {
  return SEARCH_ENGINES.find(e => e.id === id) || SEARCH_ENGINES[0]!;
}

export function buildEngineSearchUrl(id: SearchEngineId, query: string): string {
  const engine = getSearchEngine(id);
  if (!engine.searchUrl) {
    return '';
  }
  return engine.searchUrl.replace('%s', encodeURIComponent(query));
}

export const SOLID_AND_GRADIENT_WALLPAPERS: BrowseokayWallpaperItem[] = [
  {
    id: 'solid-obsidian',
    collection: 'gradients',
    type: 'gradient',
    title: '曜石深灰',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'linear-gradient(155deg, #1b1e24 0%, #101216 100%)',
  },
  {
    id: 'solid-slate-blue',
    collection: 'gradients',
    type: 'gradient',
    title: '深海石板',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'linear-gradient(150deg, #182838 0%, #0f1722 100%)',
  },
  {
    id: 'solid-pine-dusk',
    collection: 'gradients',
    type: 'gradient',
    title: '墨松林影',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'linear-gradient(145deg, #172b28 0%, #0d1918 100%)',
  },
  {
    id: 'solid-indigo-night',
    collection: 'gradients',
    type: 'gradient',
    title: '靛蓝夜幕',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'linear-gradient(145deg, #212546 0%, #111326 100%)',
  },
  {
    id: 'solid-warm-charcoal',
    collection: 'gradients',
    type: 'gradient',
    title: '暖炭微光',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'linear-gradient(145deg, #2c2422 0%, #161211 100%)',
  },
  {
    id: 'solid-plum-velvet',
    collection: 'gradients',
    type: 'gradient',
    title: '暮梅深紫',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'linear-gradient(145deg, #2b1d2f 0%, #150e19 100%)',
  },
  {
    id: 'grad-alpine-mist',
    collection: 'gradients',
    type: 'gradient',
    title: '高山薄雾',
    credit: 'Browseokay',
    tone: 'light',
    css_background: 'linear-gradient(135deg, #eef2f6 0%, #d8e1eb 52%, #e6eaef 100%)',
  },
  {
    id: 'grad-warm-sand',
    collection: 'gradients',
    type: 'gradient',
    title: '素砂晨纸',
    credit: 'Browseokay',
    tone: 'light',
    css_background: 'linear-gradient(135deg, #f5f1ea 0%, #e7dfd1 100%)',
  },
  {
    id: 'grad-nordic-sky',
    collection: 'gradients',
    type: 'gradient',
    title: '北欧晴岚',
    credit: 'Browseokay',
    tone: 'light',
    css_background: 'linear-gradient(145deg, #dfeaf4 0%, #c4d7ea 50%, #dce7f2 100%)',
  },
  {
    id: 'grad-sage-silk',
    collection: 'gradients',
    type: 'gradient',
    title: '鼠尾草雾',
    credit: 'Browseokay',
    tone: 'light',
    css_background: 'linear-gradient(145deg, #e1ebe6 0%, #c8d8cf 100%)',
  },
  {
    id: 'grad-aurora-teal',
    collection: 'gradients',
    type: 'gradient',
    title: '极光青澜',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'radial-gradient(circle at 20% 20%, #24576b 0%, transparent 55%), radial-gradient(circle at 82% 78%, #1d3c5e 0%, #0f1b29 100%)',
  },
  {
    id: 'grad-sunset-amber',
    collection: 'gradients',
    type: 'gradient',
    title: '日落琥珀',
    credit: 'Browseokay',
    tone: 'dark',
    css_background: 'radial-gradient(circle at 75% 22%, #6d3a2c 0%, transparent 52%), linear-gradient(155deg, #33222b 0%, #17141d 100%)',
  },
];

export const DEFAULT_BO_CONFIG: BrowseokayNtpConfig = {
  headerMode: 'logo',
  showSearchbox: true,
  searchSize: 60,
  searchRadius: 28,
  searchOpacity: 50,
  showOneGoogleBar: true,
  showCards: false,
  showRandomFab: false,
  showShortcuts: true,
  shortcutMode: 'custom',
  openSiteNewTab: false,
  gridWidthPct: 84,
  gridColGap: 36,
  gridRowGap: 36,
  iconDensity: 'normal',
  iconStyle: 'original',
  iconRadius: 50,
  iconSize: 72,
  iconOpacity: 75,
  iconShadow: true,
  hideIconLabel: false,
  wallpaperSource: 'all',
  favoriteWallpapers: [],
  recentWallpapers: [],
  iconLaunchAnim: true,
  labelShadow: true,
  labelSize: 12,
  labelColor: '',
  pageAnimation: 'slide',
  pageLoop: true,
  keepSearchText: false,
  hideSearchButtons: false,
  showVoiceSearch: true,
  showLensSearch: true,
  wallpaperAutoInterval: 'never',
  wallpaperLastRotatedAt: 0,
  openSearchNewTab: false,
  desktopZoom: 100,
  showPageArrows: false,
  cloudSyncEnabled: true,
  lastSyncVersion: 0,
  lastSyncAt: '',
  localModifiedAt: 0,
  lastSyncedLocalModifiedAt: 0,
  showHeader: true,
  headerTimeFormat: 'auto',
  headerShowSeconds: false,
  headerShowDate: true,
  headerShowWeekday: true,
  headerSubtitle: 'BROWSEOKAY',
  headerSize: 100,
  headerOpacity: 75,
  headerColor: '',
  headerShadow: true,
  searchEngine: 'default',
  showCornerButton: true,
};

/**
 * Unified responsive scale factor for the Browseokay NTP canvas.
 * Baseline 1440x900 = 1.0, smoothly clamped to [0.62, 1.65] so small/split
 * windows stay spacious and 2.5K/4K screens never look tiny.
 */
export function computeCanvasScale(canvasW: number, canvasH: number): number {
  const w = Math.max(320, canvasW || 1440);
  const h = Math.max(240, canvasH || 900);
  return Math.min(1.65, Math.max(0.45, Math.min(w / 1440, h / 900)));
}

export interface BrandPreset {
  key: string;
  hosts: string[];
  title: string;
  bg: string;
  fg: string;
  darkFg: string;
  renderSvg: () => TemplateResult;
}

export const BRAND_PRESETS: BrandPreset[] = [
  {
    key: 'browseokay',
    hosts: ['browseokay.okayok.ai', 'browseokay.ai', 'okayok.ai'],
    title: 'Browseokay',
    bg: 'linear-gradient(145deg, #1e1e22 0%, #0d0d0f 100%)',
    fg: '#faf9f6',
    darkFg: '#faf9f6',
    renderSvg: () => html`<svg viewBox="0 0 256 256"><g transform="translate(128,128) scale(1.36) translate(-128,-131)"><path fill-rule="evenodd" fill="#ff4d24" d="M 132.837 122.886 A 48.00 48.00 0 1 1 132.837 181.114 A 56.00 56.00 0 0 0 132.837 122.886 Z M 171.00 128.00 A 24.00 24.00 0 1 0 171.00 176.00 A 24.00 24.00 0 1 0 171.00 128.00 Z"/><path fill-rule="evenodd" fill="currentColor" d="M 37.00 64.50 Q 37.00 62.00 39.50 62.00 H 58.50 Q 61.00 62.00 61.00 64.50 V 110.43 A 48.00 48.00 0 1 1 37.00 152.00 Z M 85.00 128.00 A 24.00 24.00 0 1 0 85.00 176.00 A 24.00 24.00 0 1 0 85.00 128.00 Z"/></g></svg>`,
  },
  {
    key: 'google',
    hosts: ['google.com', 'google.com.hk'],
    title: 'Google',
    bg: '#ffffff',
    fg: '#1f1f1f',
    darkFg: '#93c5fd',
    renderSvg: () => html`<svg viewBox="0 0 24 24"><path fill="#4285F4" d="M20.6 12.2c0-.6-.1-1.3-.2-1.9H12v3.6h4.8c-.2 1.1-.8 2-1.8 2.7v2.2h2.9c1.7-1.6 2.7-3.9 2.7-6.6z"/><path fill="#34A853" d="M12 21c2.4 0 4.5-.8 6-2.2l-2.9-2.2c-.8.5-1.9.9-3.1.9-2.4 0-4.4-1.6-5.1-3.8H3.9v2.3C5.4 19 8.5 21 12 21z"/><path fill="#FBBC05" d="M6.9 13.7c-.2-.5-.3-1.1-.3-1.7s.1-1.2.3-1.7V8H3.9C3.3 9.2 3 10.6 3 12s.3 2.8.9 4l3-2.3z"/><path fill="#EA4335" d="M12 6.5c1.3 0 2.5.5 3.5 1.4l2.6-2.6C16.5 3.8 14.4 3 12 3 8.5 3 5.4 5 3.9 8l3 2.3c.7-2.2 2.7-3.8 5.1-3.8z"/></svg>`,
  },
  {
    key: 'openai',
    hosts: ['chatgpt.com', 'openai.com'],
    title: 'ChatGPT',
    bg: '#10a37f',
    fg: '#ffffff',
    darkFg: '#34d399',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M22.2819 9.8211a5.9847 5.9847 0 0 0-.5157-4.9108 6.0462 6.0462 0 0 0-6.5098-2.9A6.0651 6.0651 0 0 0 4.9807 4.1818a5.9847 5.9847 0 0 0-3.9977 2.9 6.0462 6.0462 0 0 0 .7427 7.0966 5.98 5.98 0 0 0 .511 4.9107 6.051 6.051 0 0 0 6.5146 2.9001A5.9847 5.9847 0 0 0 13.2599 24a6.0557 6.0557 0 0 0 5.7718-4.2058 5.9894 5.9894 0 0 0 3.9977-2.9001 6.0557 6.0557 0 0 0-.7475-7.0729zm-9.022 12.6081a4.4755 4.4755 0 0 1-2.8764-1.0408l.1419-.0804 4.7783-2.7582a.7948.7948 0 0 0 .3927-.6813v-6.7369l2.02 1.1686a.071.071 0 0 1 .038.052v5.5826a4.504 4.504 0 0 1-4.4945 4.4944zm-9.6607-4.1254a4.4708 4.4708 0 0 1-.5346-3.0137l.142.0852 4.783 2.7582a.7712.7712 0 0 0 .7806 0l5.8428-3.3685v2.3324a.0804.0804 0 0 1-.0332.0615L9.74 19.9502a4.4992 4.4992 0 0 1-6.1408-1.6464zM2.3408 7.8956a4.485 4.485 0 0 1 2.3655-1.9728V11.6a.7664.7664 0 0 0 .3879.6765l5.8144 3.3543-2.0201 1.1685a.0757.0757 0 0 1-.071 0l-4.8303-2.7865A4.504 4.504 0 0 1 2.3408 7.872zm16.5963 3.8558L13.1038 8.364 15.1192 7.2a.0757.0757 0 0 1 .071 0l4.8303 2.7913a4.4944 4.4944 0 0 1-.6765 8.1042v-5.6772a.79.79 0 0 0-.407-.667zm2.0107-3.0231l-.142-.0852-4.7735-2.7818a.7759.7759 0 0 0-.7854 0L9.409 9.2297V6.8974a.0662.0662 0 0 1 .0284-.0615l4.8303-2.7866a4.4992 4.4992 0 0 1 6.6802 4.66zM8.3065 12.863l-2.02-1.1638a.0804.0804 0 0 1-.038-.0567V6.0742a4.4992 4.4992 0 0 1 7.3757-3.4537l-.142.0805L8.704 5.459a.7948.7948 0 0 0-.3927.6813zm1.0976-2.3654l2.602-1.4998 2.6069 1.4998v2.9994l-2.5974 1.4997-2.6067-1.4997Z"/></svg>`,
  },
  {
    key: 'claude',
    hosts: ['claude.ai', 'anthropic.com'],
    title: 'Claude',
    bg: '#d97757',
    fg: '#ffffff',
    darkFg: '#f59e0b',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="m4.7144 15.9555 4.7174-2.6471.079-.2307-.079-.1275h-.2307l-.7893-.0486-2.6956-.0729-2.3375-.0971-2.2646-.1214-.5707-.1215-.5343-.7042.0546-.3522.4797-.3218.686.0608 1.5179.1032 2.2767.1578 1.6514.0972 2.4468.255h.3886l.0546-.1579-.1336-.0971-.1032-.0972L6.973 9.8356l-2.55-1.6879-1.3356-.9714-.7225-.4918-.3643-.4614-.1578-1.0078.6557-.7225.8803.0607.2246.0607.8925.686 1.9064 1.4754 2.4893 1.8336.3643.3035.1457-.1032.0182-.0728-.164-.2733-1.3539-2.4467-1.445-2.4893-.6435-1.032-.17-.6194c-.0607-.255-.1032-.4674-.1032-.7285L6.287.1335 6.6997 0l.9957.1336.419.3642.6192 1.4147 1.0018 2.2282 1.5543 3.0296.4553.8985.2429.8318.091.255h.1579v-.1457l.1275-1.706.2368-2.0947.2307-2.6957.0789-.7589.3764-.9107.7468-.4918.5828.2793.4797.686-.0668.4433-.2853 1.8517-.5586 2.9021-.3643 1.9429h.2125l.2429-.2429.9835-1.3053 1.6514-2.0643.7286-.8196.85-.9046.5464-.4311h1.0321l.759 1.1293-.34 1.1657-1.0625 1.3478-.8804 1.1414-1.2628 1.7-.7893 1.36.0729.1093.1882-.0183 2.8535-.607 1.5421-.2794 1.8396-.3157.8318.3886.091.3946-.3278.8075-1.967.4857-2.3072.4614-3.4364.8136-.0425.0304.0486.0607 1.5482.1457.6618.0364h1.621l3.0175.2247.7892.522.4736.6376-.079.4857-1.2142.6193-1.6393-.3886-3.825-.9107-1.3113-.3279h-.1822v.1093l1.0929 1.0686 2.0035 1.8092 2.5075 2.3314.1275.5768-.3218.4554-.34-.0486-2.2039-1.6575-.85-.7468-1.9246-1.621h-.1275v.17l.4432.6496 2.3436 3.5214.1214 1.0807-.17.3521-.6071.2125-.6679-.1214-1.3721-1.9246L14.38 17.959l-1.1414-1.9428-.1397.079-.674 7.2552-.3156.3703-.7286.2793-.6071-.4614-.3218-.7468.3218-1.4753.3886-1.9246.3157-1.53.2853-1.9004.17-.6314-.0121-.0425-.1397.0182-1.4328 1.9672-2.1796 2.9446-1.7243 1.8456-.4128.164-.7164-.3704.0667-.6618.4008-.5889 2.386-3.0357 1.4389-1.882.929-1.0868-.0062-.1579h-.0546l-6.3385 4.1164-1.1293.1457-.4857-.4554.0608-.7467.2307-.2429 1.9064-1.3114Z"/></svg>`,
  },
  {
    key: 'deepseek',
    hosts: ['chat.deepseek.com', 'deepseek.com'],
    title: 'DeepSeek',
    bg: 'linear-gradient(145deg, #5b7bff 0%, #3b5bfd 100%)',
    fg: '#ffffff',
    darkFg: '#818cf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M23.748 4.482c-.254-.124-.364.113-.512.234-.051.039-.094.09-.137.136-.372.397-.806.657-1.373.626-.829-.046-1.537.214-2.163.848-.133-.782-.575-1.248-1.247-1.548-.352-.156-.708-.311-.955-.65-.172-.241-.219-.51-.305-.774-.055-.16-.11-.323-.293-.35-.2-.031-.278.136-.356.276-.313.572-.434 1.202-.422 1.84.027 1.436.633 2.58 1.838 3.393.137.093.172.187.129.323-.082.28-.18.552-.266.833-.055.179-.137.217-.329.14a5.526 5.526 0 01-1.736-1.18c-.857-.828-1.631-1.742-2.597-2.458a11.365 11.365 0 00-.689-.471c-.985-.957.13-1.743.388-1.836.27-.098.093-.432-.779-.428-.872.004-1.67.295-2.687.684a3.055 3.055 0 01-.465.137 9.597 9.597 0 00-2.883-.102c-1.885.21-3.39 1.102-4.497 2.623C.082 8.606-.231 10.684.152 12.85c.403 2.284 1.569 4.175 3.36 5.653 1.858 1.533 3.997 2.284 6.438 2.14 1.482-.085 3.133-.284 4.994-1.86.47.234.962.327 1.78.397.63.059 1.236-.03 1.705-.128.735-.156.684-.837.419-.961-2.155-1.004-1.682-.595-2.113-.926 1.096-1.296 2.746-2.642 3.392-7.003.05-.347.007-.565 0-.845-.004-.17.035-.237.23-.256a4.173 4.173 0 001.545-.475c1.396-.763 1.96-2.015 2.093-3.517.02-.23-.004-.467-.247-.588zM11.581 18c-2.089-1.642-3.102-2.183-3.52-2.16-.392.024-.321.471-.235.763.09.288.207.486.371.739.114.167.192.416-.113.603-.673.416-1.842-.14-1.897-.167-1.361-.802-2.5-1.86-3.301-3.307-.774-1.393-1.224-2.887-1.298-4.482-.02-.386.093-.522.477-.592a4.696 4.696 0 011.529-.039c2.132.312 3.946 1.265 5.468 2.774.868.86 1.525 1.887 2.202 2.891.72 1.066 1.494 2.082 2.48 2.914.348.292.625.514.891.677-.802.09-2.14.11-3.054-.614zm1-6.44a.306.306 0 01.415-.287.302.302 0 01.2.288.306.306 0 01-.31.307.303.303 0 01-.304-.308zm3.11 1.596c-.2.081-.399.151-.59.16a1.245 1.245 0 01-.798-.254c-.274-.23-.47-.358-.552-.758a1.73 1.73 0 01.016-.588c.07-.327-.008-.537-.239-.727-.187-.156-.426-.199-.688-.199a.559.559 0 01-.254-.078c-.11-.054-.2-.19-.114-.358.028-.054.16-.186.192-.21.356-.202.767-.136 1.146.016.352.144.618.408 1.001.782.391.451.462.576.685.914.176.265.336.537.445.848.067.195-.019.354-.25.452z"/></svg>`,
  },
  {
    key: 'grok',
    hosts: ['grok.com', 'x.ai'],
    title: 'Grok',
    bg: '#111114',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M9.27 15.29l7.978-5.897c.391-.29.95-.177 1.137.272.98 2.369.542 5.215-1.41 7.169-1.951 1.954-4.667 2.382-7.149 1.406l-2.711 1.257c3.889 2.661 8.611 2.003 11.562-.953 2.341-2.344 3.066-5.539 2.388-8.42l.006.007c-.983-4.232.242-5.924 2.75-9.383.06-.082.12-.164.179-.248l-3.301 3.305v-.01L9.267 15.292M7.623 16.723c-2.792-2.67-2.31-6.801.071-9.184 1.761-1.763 4.647-2.483 7.166-1.425l2.705-1.25a7.808 7.808 0 00-1.829-1A8.975 8.975 0 005.984 5.83c-2.533 2.536-3.33 6.436-1.962 9.764 1.022 2.487-.653 4.246-2.34 6.022-.599.63-1.199 1.259-1.682 1.925l7.62-6.815"/></svg>`,
  },
  {
    key: 'doubao',
    hosts: ['doubao.com'],
    title: '豆包',
    bg: 'linear-gradient(145deg, #3b82f6 0%, #2563eb 100%)',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M5.31 15.756c.172-3.75 1.883-5.999 2.549-6.739-3.26 2.058-5.425 5.658-6.358 8.308v1.12C1.501 21.513 4.226 24 7.59 24a6.59 6.59 0 002.2-.375c.353-.12.7-.248 1.039-.378.913-.899 1.65-1.91 2.243-2.992-4.877 2.431-7.974.072-7.763-4.5l.002.001z"/><path d="M22.57 10.283c-1.212-.901-4.109-2.404-7.397-2.8.295 3.792.093 8.766-2.1 12.773a12.782 12.782 0 01-2.244 2.992c3.764-1.448 6.746-3.457 8.596-5.219 2.82-2.683 3.353-5.178 3.361-6.66a2.737 2.737 0 00-.216-1.084v-.002zM14.303 1.867C12.955.7 11.248 0 9.39 0 7.532 0 5.883.677 4.545 1.807 2.791 3.29 1.627 5.557 1.5 8.125v9.201c.932-2.65 3.097-6.25 6.357-8.307.5-.318 1.025-.595 1.569-.829 1.883-.801 3.878-.932 5.746-.706-.222-2.83-.718-5.002-.87-5.617h.001z"/><path d="M17.305 4.961a199.47 199.47 0 01-1.08-1.094c-.202-.213-.398-.419-.586-.622l-1.333-1.378c.151.615.648 2.786.869 5.617 3.288.395 6.185 1.898 7.396 2.8-1.306-1.275-3.475-3.487-5.266-5.323z"/></svg>`,
  },
  {
    key: 'qianwen',
    hosts: ['qianwen.com', 'tongyi.aliyun.com', 'qwen.ai'],
    title: '通义千问',
    bg: 'linear-gradient(145deg, #6d5dfc 0%, #4f46e5 100%)',
    fg: '#ffffff',
    darkFg: '#a78bfa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M19.713 2.825h-5.907c0-.251-.066-.503-.196-.728L12.819.728A1.46 1.46 0 0 0 11.559 0h-1.58c-.52 0-1 .275-1.26.728l-2.42 4.19a1.45 1.45 0 0 0 0 1.453l.791 1.37c.26.448.74.727 1.26.727h11.36c.52 0 1-.275 1.26-.728l.79-1.37a1.45 1.45 0 0 0 0-1.451l-.79-1.37a1.46 1.46 0 0 0-1.26-.728zM.195 9.905l2.951 5.115a1.46 1.46 0 0 0-.531.531l-.791 1.37a1.45 1.45 0 0 0 0 1.452l.79 1.37c.26.448.74.727 1.26.727h4.84c.52 0 1-.275 1.26-.728l.79-1.37a1.45 1.45 0 0 0 0-1.451L5.086 7.083a1.46 1.46 0 0 0-1.26-.728h-1.58c-.52 0-1 .276-1.26.728l-.79 1.37a1.45 1.45 0 0 0 0 1.452m15.888 13.367 2.951-5.115c.217.125.469.196.728.196h1.582c.52 0 1-.275 1.26-.728l.79-1.37a1.45 1.45 0 0 0 0-1.451l-2.42-4.191a1.46 1.46 0 0 0-1.259-.728h-1.582c-.52 0-1 .276-1.259.728l-5.678 9.838a1.45 1.45 0 0 0 0 1.452l.79 1.37c.26.448.74.727 1.26.727h1.582c.52 0 1-.275 1.26-.728z"/></svg>`,
  },
  {
    key: 'kimi',
    hosts: ['kimi.moonshot.cn', 'kimi.ai', 'moonshot.cn'],
    title: 'Kimi',
    bg: '#111114',
    fg: '#ffffff',
    darkFg: '#e4e4e7',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M21.846 0a1.923 1.923 0 110 3.846H20.15a.226.226 0 01-.227-.226V1.923C19.923.861 20.784 0 21.846 0z"/><path d="M11.065 11.199l7.257-7.2c.137-.136.06-.41-.116-.41H14.3a.164.164 0 00-.117.051l-7.82 7.756c-.122.12-.302.013-.302-.179V3.82c0-.127-.083-.23-.185-.23H3.186c-.103 0-.186.103-.186.23V19.77c0 .128.083.23.186.23h2.69c.103 0 .186-.102.186-.23v-3.25c0-.069.025-.135.069-.178l2.424-2.406a.158.158 0 01.205-.023l6.484 4.772a7.677 7.677 0 003.453 1.283c.108.012.2-.095.2-.23v-3.06c0-.117-.07-.212-.164-.227a5.028 5.028 0 01-2.027-.807l-5.613-4.064c-.117-.078-.132-.279-.028-.381z"/></svg>`,
  },
  {
    key: 'gemini',
    hosts: ['gemini.google.com'],
    title: 'Gemini',
    bg: 'linear-gradient(145deg, #1d4ed8 0%, #4f46e5 100%)',
    fg: '#ffffff',
    darkFg: '#93c5fd',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M20.616 10.835a14.147 14.147 0 01-4.45-3.001 14.111 14.111 0 01-3.678-6.452.503.503 0 00-.975 0 14.134 14.134 0 01-3.679 6.452 14.155 14.155 0 01-4.45 3.001c-.65.28-1.318.505-2.002.678a.502.502 0 000 .975c.684.172 1.35.397 2.002.677a14.147 14.147 0 014.45 3.001 14.112 14.112 0 013.679 6.453.502.502 0 00.975 0c.172-.685.397-1.351.677-2.003a14.145 14.145 0 013.001-4.45 14.113 14.113 0 016.453-3.678.503.503 0 000-.975 13.245 13.245 0 01-2.003-.678z"/></svg>`,
  },
  {
    key: 'github',
    hosts: ['github.com'],
    title: 'GitHub',
    bg: '#181717',
    fg: '#ffffff',
    darkFg: '#e2e8f0',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 .297c-6.63 0-12 5.373-12 12 0 5.303 3.438 9.8 8.205 11.385.6.113.82-.258.82-.577 0-.285-.01-1.04-.015-2.04-3.338.724-4.042-1.61-4.042-1.61C4.422 18.07 3.633 17.7 3.633 17.7c-1.087-.744.084-.729.084-.729 1.205.084 1.838 1.236 1.838 1.236 1.07 1.835 2.809 1.305 3.495.998.108-.776.417-1.305.76-1.605-2.665-.3-5.466-1.332-5.466-5.93 0-1.31.465-2.38 1.235-3.22-.135-.303-.54-1.523.105-3.176 0 0 1.005-.322 3.3 1.23.96-.267 1.98-.399 3-.405 1.02.006 2.04.138 3 .405 2.28-1.552 3.285-1.23 3.285-1.23.645 1.653.24 2.873.12 3.176.765.84 1.23 1.91 1.23 3.22 0 4.61-2.805 5.625-5.475 5.92.42.36.81 1.096.81 2.22 0 1.606-.015 2.896-.015 3.286 0 .315.21.69.825.57C20.565 22.092 24 17.592 24 12.297c0-6.627-5.373-12-12-12"/></svg>`,
  },
  {
    key: 'vercel',
    hosts: ['vercel.com'],
    title: 'Vercel',
    bg: '#09090b',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="m12 1.608 12 20.784H0Z"/></svg>`,
  },
  {
    key: 'cloudflare',
    hosts: ['cloudflare.com', 'dash.cloudflare.com'],
    title: 'Cloudflare',
    bg: 'linear-gradient(145deg, #f97316 0%, #ea580c 100%)',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M16.5088 16.8447c.1475-.5068.0908-.9707-.1553-1.3154-.2246-.3164-.6045-.499-1.0615-.5205l-8.6592-.1123a.1559.1559 0 0 1-.1333-.0713c-.0283-.042-.0351-.0986-.021-.1553.0278-.084.1123-.1484.2036-.1562l8.7359-.1123c1.0351-.0489 2.1601-.8868 2.5537-1.9136l.499-1.3013c.0215-.0561.0293-.1128.0147-.168-.5625-2.5463-2.835-4.4453-5.5499-4.4453-2.5039 0-4.6284 1.6177-5.3876 3.8614-.4927-.3658-1.1187-.5625-1.794-.499-1.2026.119-2.1665 1.083-2.2861 2.2856-.0283.31-.0069.6128.0635.894C1.5683 13.171 0 14.7754 0 16.752c0 .1748.0142.3515.0352.5273.0141.083.0844.1475.1689.1475h15.9814c.0909 0 .1758-.0645.2032-.1553l.12-.4268zm2.7568-5.5634c-.0771 0-.1611 0-.2383.0112-.0566 0-.1054.0415-.127.0976l-.3378 1.1744c-.1475.5068-.0918.9707.1543 1.3164.2256.3164.6055.498 1.0625.5195l1.8437.1133c.0557 0 .1055.0263.1329.0703.0283.043.0351.1074.0214.1562-.0283.084-.1132.1485-.204.1553l-1.921.1123c-1.041.0488-2.1582.8867-2.5527 1.914l-.1406.3585c-.0283.0713.0215.1416.0986.1416h6.5977c.0771 0 .1474-.0489.169-.126.1122-.4082.1757-.837.1757-1.2803 0-2.6025-2.125-4.727-4.7344-4.727"/></svg>`,
  },
  {
    key: 'volcengine',
    hosts: ['volcengine.com', 'console.volcengine.com'],
    title: '火山引擎',
    bg: 'linear-gradient(145deg, #2563eb 0%, #1d4ed8 100%)',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M7.29 5.36L3.148 21.737a.215.215 0 00.203.261h8.29a.214.214 0 00.215-.261L7.7 5.359a.214.214 0 00-.41 0z"/><path d="M4.553 16.18l-1.406 5.558a.214.214 0 00.203.261h2.42-4.551a.214.214 0 01-.214-.26l2.275-8.961a.214.214 0 01.409 0l.864 3.402z"/><path d="M14.44.15a.214.214 0 00-.41 0L8.366 21.739a.214.214 0 00.214.261H19.9a.214.214 0 00.215-.261L14.44.151z"/><path d="M16.694 22h3.207a.215.215 0 00.214-.262l-1.839-6.993 1.164-4.592a.214.214 0 01.411 0l2.951 11.586a.214.214 0 01-.214.261h-5.894z"/><path d="M10.278 7.741L6.685 21.736a.214.214 0 00.214.264h7.17a.216.216 0 00.214-.166.216.216 0 000-.098L10.687 7.742a.214.214 0 00-.409 0z"/></svg>`,
  },
  {
    key: 'tencentcloud',
    hosts: ['cloud.tencent.com', 'console.cloud.tencent.com'],
    title: '腾讯云',
    bg: 'linear-gradient(145deg, #0ea5e9 0%, #0284c7 100%)',
    fg: '#ffffff',
    darkFg: '#38bdf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M20.0483 17.1416C19.6945 17.4914 18.987 18.0161 17.7488 18.0161C17.2182 18.0161 16.5991 18.0161 16.3338 18.0161C15.98 18.0161 13.3268 18.0161 10.143 18.0161C12.4424 15.8298 14.3881 13.9932 14.565 13.8183C14.7419 13.6434 15.1841 13.2061 15.6263 12.8563C16.5107 12.0692 17.2182 11.9817 17.8373 11.9817C18.7217 11.9817 19.4292 12.3316 20.0483 12.8563C21.2864 13.9932 21.2864 16.0047 20.0483 17.1416ZM21.5518 11.457C20.6674 10.495 19.3408 9.88281 17.9257 9.88281C16.6875 9.88281 15.6263 10.3201 14.6534 11.0197C14.2997 11.3695 13.769 11.7194 13.3268 12.2441C12.9731 12.5939 5.36719 19.9401 5.36719 19.9401C5.80939 20.0276 6.34003 20.0276 6.78223 20.0276C7.22443 20.0276 16.0685 20.0276 16.4222 20.0276C17.1298 20.0276 17.6604 20.0276 18.191 19.9401C19.3408 19.8527 20.4905 19.4154 21.4633 18.5409C23.4975 16.6168 23.4975 13.381 21.5518 11.457Z"/><path d="M9.1701 10.9323C8.19726 10.2326 7.22442 9.88281 6.07469 9.88281C4.65965 9.88281 3.33304 10.495 2.44864 11.457C0.502952 13.4685 0.502952 16.6168 2.53708 18.6283C3.42148 19.4154 4.30589 19.8527 5.36717 19.9401L7.4013 18.0161C7.04754 18.0161 6.60533 18.0161 6.25157 18.0161C5.10185 17.9287 4.39433 17.5789 3.95212 17.1416C2.71396 15.9172 2.71396 13.9932 3.86368 12.7688C4.48277 12.1566 5.19029 11.8943 6.07469 11.8943C6.60533 11.8943 7.4013 11.9817 8.19726 12.7688C8.55102 13.1186 9.52386 13.8183 9.87763 14.1681H9.96607L11.2927 12.8563V12.7688C10.6736 12.1566 9.70075 11.3695 9.1701 10.9323Z"/><path d="M18.4564 8.74536C17.4836 6.12171 14.9188 4.28516 12.0003 4.28516C8.5511 4.28516 5.80945 6.82135 5.27881 9.96973C5.54413 9.96973 5.80945 9.88228 6.16321 9.88228C6.51697 9.88228 6.95917 9.96973 7.31294 9.96973C7.75514 7.78336 9.70082 6.20917 12.0003 6.20917C13.946 6.20917 15.6263 7.34608 16.4223 9.00773C16.4223 9.00773 16.5107 9.09518 16.5107 9.00773C17.1298 8.92027 17.8373 8.74536 18.4564 8.74536C18.4564 8.83282 18.4564 8.83282 18.4564 8.74536Z"/></svg>`,
  },
  {
    key: 'figma',
    hosts: ['figma.com'],
    title: 'Figma',
    bg: '#1e1e1e',
    fg: '#ffffff',
    darkFg: '#c084fc',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M9.5 4h2.5v5H9.5a2.5 2.5 0 0 1 0-5z" fill="#f24e1e"/><path d="M12 4h2.5a2.5 2.5 0 0 1 0 5H12V4z" fill="#ff7262"/><path d="M9.5 9H12v5H9.5a2.5 2.5 0 0 1 0-5z" fill="#a259ff"/><circle cx="14.5" cy="11.5" r="2.5" fill="#1abcfe"/><path d="M9.5 14H12v2.5a2.5 2.5 0 1 1-2.5-2.5z" fill="#0acf83"/></svg>`,
  },
  {
    key: 'linear',
    hosts: ['linear.app'],
    title: 'Linear',
    bg: 'linear-gradient(145deg, #6366f1 0%, #4f46e5 100%)',
    fg: '#ffffff',
    darkFg: '#818cf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M2.886 4.18A11.982 11.982 0 0 1 11.99 0C18.624 0 24 5.376 24 12.009c0 3.64-1.62 6.903-4.18 9.105L2.887 4.18ZM1.817 5.626l16.556 16.556c-.524.33-1.075.62-1.65.866L.951 7.277c.247-.575.537-1.126.866-1.65ZM.322 9.163l14.515 14.515c-.71.172-1.443.282-2.195.322L0 11.358a12 12 0 0 1 .322-2.195Zm-.17 4.862 9.823 9.824a12.02 12.02 0 0 1-9.824-9.824Z"/></svg>`,
  },
  {
    key: 'gmail',
    hosts: ['mail.google.com'],
    title: 'Gmail',
    bg: '#ffffff',
    fg: '#ea4335',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M4.2 7.2v9.6a1.2 1.2 0 0 0 1.2 1.2h2.2V11l4.4 3.3L16.4 11v7h2.2a1.2 1.2 0 0 0 1.2-1.2V7.2L16.4 9.8 12 13.1 7.6 9.8 4.2 7.2z" fill="#4285F4"/><path d="M4.2 7.2L7.6 9.8V18H5.4a1.2 1.2 0 0 1-1.2-1.2V7.2z" fill="#4285F4"/><path d="M19.8 7.2L16.4 9.8V18h2.2a1.2 1.2 0 0 0 1.2-1.2V7.2z" fill="#34A853"/><path d="M4.2 7.2a1.5 1.5 0 0 1 2.4-1.2L12 10l5.4-4a1.5 1.5 0 0 1 2.4 1.2l-3.4 2.6L12 13.1 7.6 9.8 4.2 7.2z" fill="#EA4335"/></svg>`,
  },
  {
    key: 'yuque',
    hosts: ['yuque.com'],
    title: '语雀',
    bg: '#ffffff',
    fg: '#00b96b',
    darkFg: '#34d399',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M17.8 5.2c-2.6-.1-4.8 1.2-6 3.1-1.3-.4-2.8-.2-4.1.6-2 1.3-3 3.7-2.7 6.2.1 1 .5 1.9 1.1 2.7 2.8.6 5.8-.3 7.8-2.4 1.5-1.6 2.3-3.7 2.3-5.9l2.6-1.5c-.2-1.5-.6-2.7-1-2.8z"/></svg>`,
  },
  {
    key: 'feishu',
    hosts: ['feishu.cn', 'larksuite.com'],
    title: '飞书',
    bg: '#ffffff',
    fg: '#3370ff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M4.5 7.4l7.8 4.5-3.4 5.9L4.5 7.4z" fill="#00d6b9"/><path d="M12.3 11.9l7.2-4.4-5.7 9.8-4.9.5 3.4-5.9z" fill="#3370ff"/><path d="M9 17.8l10.5-10.3-4 10.6-6.5-.3z" fill="#1456f0" fill-opacity="0.9"/></svg>`,
  },
  {
    key: 'youtube',
    hosts: ['youtube.com', 'youtu.be'],
    title: 'YouTube',
    bg: '#ff0000',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M23.498 6.186a3.016 3.016 0 0 0-2.122-2.136C19.505 3.545 12 3.545 12 3.545s-7.505 0-9.377.505A3.017 3.017 0 0 0 .502 6.186C0 8.07 0 12 0 12s0 3.93.502 5.814a3.016 3.016 0 0 0 2.122 2.136c1.871.505 9.376.505 9.376.505s7.505 0 9.377-.505a3.015 3.015 0 0 0 2.122-2.136C24 15.93 24 12 24 12s0-3.93-.502-5.814zM9.545 15.568V8.432L15.818 12l-6.273 3.568z"/></svg>`,
  },
  {
    key: 'bilibili',
    hosts: ['bilibili.com'],
    title: '哔哩哔哩',
    bg: '#fb7299',
    fg: '#ffffff',
    darkFg: '#f472b6',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M17.813 4.653h.854c1.51.054 2.769.578 3.773 1.574 1.004.995 1.524 2.249 1.56 3.76v7.36c-.036 1.51-.556 2.769-1.56 3.773s-2.262 1.524-3.773 1.56H5.333c-1.51-.036-2.769-.556-3.773-1.56S.036 18.858 0 17.347v-7.36c.036-1.511.556-2.765 1.56-3.76 1.004-.996 2.262-1.52 3.773-1.574h.774l-1.174-1.12a1.234 1.234 0 0 1-.373-.906c0-.356.124-.658.373-.907l.027-.027c.267-.249.573-.373.92-.373.347 0 .653.124.92.373L9.653 4.44c.071.071.134.142.187.213h4.267a.836.836 0 0 1 .16-.213l2.853-2.747c.267-.249.573-.373.92-.373.347 0 .662.151.929.4.267.249.391.551.391.907 0 .355-.124.657-.373.906zM5.333 7.24c-.746.018-1.373.276-1.88.773-.506.498-.769 1.13-.786 1.894v7.52c.017.764.28 1.395.786 1.893.507.498 1.134.756 1.88.773h13.334c.746-.017 1.373-.275 1.88-.773.506-.498.769-1.129.786-1.893v-7.52c-.017-.765-.28-1.396-.786-1.894-.507-.497-1.134-.755-1.88-.773zM8 11.107c.373 0 .684.124.933.373.25.249.383.569.4.96v1.173c-.017.391-.15.711-.4.96-.249.25-.56.374-.933.374s-.684-.125-.933-.374c-.25-.249-.383-.569-.4-.96V12.44c0-.373.129-.689.386-.947.258-.257.574-.386.947-.386zm8 0c.373 0 .684.124.933.373.25.249.383.569.4.96v1.173c-.017.391-.15.711-.4.96-.249.25-.56.374-.933.374s-.684-.125-.933-.374c-.25-.249-.383-.569-.4-.96V12.44c.017-.391.15-.711.4-.96.249-.249.56-.373.933-.373Z"/></svg>`,
  },
  {
    key: 'x',
    hosts: ['x.com', 'twitter.com'],
    title: 'X',
    bg: '#09090b',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M14.234 10.162 22.977 0h-2.072l-7.591 8.824L7.251 0H.258l9.168 13.343L.258 24H2.33l8.016-9.318L16.749 24h6.993zm-2.837 3.299-.929-1.329L3.076 1.56h3.182l5.965 8.532.929 1.329 7.754 11.09h-3.182z"/></svg>`,
  },
  {
    key: 'zhihu',
    hosts: ['zhihu.com'],
    title: '知乎',
    bg: '#0066ff',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M5.721 0C2.251 0 0 2.25 0 5.719V18.28C0 21.751 2.252 24 5.721 24h12.56C21.751 24 24 21.75 24 18.281V5.72C24 2.249 21.75 0 18.281 0zm1.964 4.078c-.271.73-.5 1.434-.68 2.11h4.587c.545-.006.445 1.168.445 1.171H9.384a58.104 58.104 0 01-.112 3.797h2.712c.388.023.393 1.251.393 1.266H9.183a9.223 9.223 0 01-.408 2.102l.757-.604c.452.456 1.512 1.712 1.906 2.177.473.681.063 2.081.063 2.081l-2.794-3.382c-.653 2.518-1.845 3.607-1.845 3.607-.523.468-1.58.82-2.64.516 2.218-1.73 3.44-3.917 3.667-6.497H4.491c0-.015.197-1.243.806-1.266h2.71c.024-.32.086-3.254.086-3.797H6.598c-.136.406-.158.447-.268.753-.594 1.095-1.603 1.122-1.907 1.155.906-1.821 1.416-3.6 1.591-4.064.425-1.124 1.671-1.125 1.671-1.125zM13.078 6h6.377v11.33h-2.573l-2.184 1.373-.401-1.373h-1.219zm1.313 1.219v8.86h.623l.263.937 1.455-.938h1.456v-8.86z"/></svg>`,
  },
  {
    key: 'unsplash',
    hosts: ['unsplash.com'],
    title: 'Unsplash',
    bg: '#111114',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M7.5 6.75V0h9v6.75h-9zm9 3.75H24V24H0V10.5h7.5v6.75h9V10.5z"/></svg>`,
  },
  {
    key: 'notion',
    hosts: ['notion.so', 'notion.site'],
    title: 'Notion',
    bg: '#ffffff',
    fg: '#111114',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M4.459 4.208c.746.606 1.026.56 2.428.466l13.215-.793c.28 0 .047-.28-.046-.326L17.86 1.968c-.42-.326-.981-.7-2.055-.607L3.01 2.295c-.466.046-.56.28-.374.466zm.793 3.08v13.904c0 .747.373 1.027 1.214.98l14.523-.84c.841-.046.935-.56.935-1.167V6.354c0-.606-.233-.933-.748-.887l-15.177.887c-.56.047-.747.327-.747.933zm14.337.745c.093.42 0 .84-.42.888l-.7.14v10.264c-.608.327-1.168.514-1.635.514-.748 0-.935-.234-1.495-.933l-4.577-7.186v6.952L12.21 19s0 .84-1.168.84l-3.222.186c-.093-.186 0-.653.327-.746l.84-.233V9.854L7.822 9.76c-.094-.42.14-1.026.793-1.073l3.456-.233 4.764 7.279v-6.44l-1.215-.139c-.093-.514.28-.887.747-.933zM1.936 1.035l13.31-.98c1.634-.14 2.055-.047 3.082.7l4.249 2.986c.7.513.934.653.934 1.213v16.378c0 1.026-.373 1.634-1.68 1.726l-15.458.934c-.98.047-1.448-.093-1.962-.747l-3.129-4.06c-.56-.747-.793-1.306-.793-1.96V2.667c0-.839.374-1.54 1.447-1.632z"/></svg>`,
  },
  {
    key: 'perplexity',
    hosts: ['perplexity.ai'],
    title: 'Perplexity',
    bg: '#1d7a82',
    fg: '#ffffff',
    darkFg: '#2dd4bf',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M22.3977 7.0896h-2.3106V.0676l-7.5094 6.3542V.1577h-1.1554v6.1966L4.4904 0v7.0896H1.6023v10.3976h2.8882V24l6.932-6.3591v6.2005h1.1554v-6.0469l6.9318 6.1807v-6.4879h2.8882V7.0896zm-3.4657-4.531v4.531h-5.355l5.355-4.531zm-13.2862.0676 4.8691 4.4634H5.6458V2.6262zM2.7576 16.332V8.245h7.8476l-6.1149 6.1147v1.9723H2.7576zm2.8882 5.0404v-3.8852h.0001v-2.6488l5.7763-5.7764v7.0111l-5.7764 5.2993zm12.7086.0248-5.7766-5.1509V9.0618l5.7766 5.7766v6.5588zm2.8882-5.0652h-1.733v-1.9723L13.3948 8.245h7.8478v8.087z"/></svg>`,
  },
  {
    key: 'stripe',
    hosts: ['stripe.com', 'dashboard.stripe.com'],
    title: 'Stripe',
    bg: '#635bff',
    fg: '#ffffff',
    darkFg: '#818cf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M13.976 9.15c-2.172-.806-3.356-1.426-3.356-2.409 0-.831.683-1.305 1.901-1.305 2.227 0 4.515.858 6.09 1.631l.89-5.494C18.252.975 15.697 0 12.165 0 9.667 0 7.589.654 6.104 1.872 4.56 3.147 3.757 4.992 3.757 7.218c0 4.039 2.467 5.76 6.476 7.219 2.585.92 3.445 1.574 3.445 2.583 0 .98-.84 1.545-2.354 1.545-1.875 0-4.965-.921-6.99-2.109l-.9 5.555C5.175 22.99 8.385 24 11.714 24c2.641 0 4.843-.624 6.328-1.813 1.664-1.305 2.525-3.236 2.525-5.732 0-4.128-2.524-5.851-6.594-7.305h.003z"/></svg>`,
  },
  {
    key: 'appstore',
    hosts: ['appstoreconnect.apple.com', 'apps.apple.com'],
    title: 'App Store',
    bg: 'linear-gradient(145deg, #2563eb 0%, #1d4ed8 100%)',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.1" stroke-linecap="round"><path d="M12 5.2L6.8 14.8M12 5.2l5.2 9.6M5.2 14.8h13.6M8.5 17.6l-1 1.6M15.5 17.6l1 1.6"/></svg>`,
  },
  {
    key: 'tencentvideo',
    hosts: ['v.qq.com'],
    title: '腾讯视频',
    bg: '#ffffff',
    fg: '#ff6a00',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M6.4 5.5l12.4 6.5-12.4 6.5V5.5z" fill="#ff5e00"/><path d="M8.6 7.7l8.2 4.3-8.2 4.3V7.7z" fill="#00b7ff"/><path d="M10.4 9.5l4.8 2.5-4.8 2.5V9.5z" fill="#73d13d"/></svg>`,
  },
  {
    key: 'juejin',
    hosts: ['juejin.cn'],
    title: '掘金',
    bg: '#1e80ff',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="m12 14.316 7.454-5.88-2.022-1.625L12 11.1l-.004.003-5.432-4.288-2.02 1.624 7.452 5.88Zm0-7.247 2.89-2.298L12 2.453l-.004-.005-2.884 2.318 2.884 2.3Zm0 11.266-.005.002-9.975-7.87L0 12.088l.194.156 11.803 9.308 7.463-5.885L24 12.085l-2.023-1.624Z"/></svg>`,
  },
  {
    key: 'qqmail',
    hosts: ['mail.qq.com', 'qq.com'],
    title: 'QQ邮箱',
    bg: '#12b7f5',
    fg: '#ffffff',
    darkFg: '#38bdf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M21.395 15.035a40 40 0 0 0-.803-2.264l-1.079-2.695c.001-.032.014-.562.014-.836C19.526 4.632 17.351 0 12 0S4.474 4.632 4.474 9.241c0 .274.013.804.014.836l-1.08 2.695a39 39 0 0 0-.802 2.264c-1.021 3.283-.69 4.643-.438 4.673.54.065 2.103-2.472 2.103-2.472 0 1.469.756 3.387 2.394 4.771-.612.188-1.363.479-1.845.835-.434.32-.379.646-.301.778.343.578 5.883.369 7.482.189 1.6.18 7.14.389 7.483-.189.078-.132.132-.458-.301-.778-.483-.356-1.233-.646-1.846-.836 1.637-1.384 2.393-3.302 2.393-4.771 0 0 1.563 2.537 2.103 2.472.251-.03.581-1.39-.438-4.673"/></svg>`,
  },
  {
    key: 'translate',
    hosts: ['translate.google.com'],
    title: 'Google 翻译',
    bg: '#4285f4',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M22.401 4.818h-9.927L10.927 0H1.599C.72 0 .002.719.002 1.599v16.275c0 .878.72 1.597 1.597 1.597h10L13.072 24H22.4c.878 0 1.597-.707 1.597-1.572V6.39c0-.865-.72-1.572-1.597-1.572zm-15.66 8.68c-2.07 0-3.75-1.68-3.75-3.75 0-2.07 1.68-3.75 3.75-3.75 1.012 0 1.86.375 2.512.976l-.99.952a2.194 2.194 0 0 0-1.522-.584c-1.305 0-2.363 1.08-2.363 2.409S5.436 12.16 6.74 12.16c1.507 0 2.13-1.08 2.19-1.808l-2.188-.002V9.066h3.51c.05.23.09.457.09.764 0 2.147-1.434 3.669-3.602 3.669zm16.757 8.93c0 .59-.492 1.072-1.097 1.072h-8.875l3.649-4.03h.005l-.74-2.302.006-.005s.568-.488 1.277-1.24c.712.771 1.63 1.699 2.818 2.805l.771-.772c-1.272-1.154-2.204-2.07-2.89-2.805.919-1.087 1.852-2.455 2.049-3.707h2.034v.002h.002v-.94h-4.532v-1.52h-1.471v1.52H14.3l-1.672-5.21.006.022h9.767c.605 0 1.097.48 1.097 1.072v16.038zm-6.484-7.311c-.536.548-.943.873-.943.873l-.008.004-1.46-4.548h4.764c-.307 1.084-.988 2.108-1.651 2.904-1.176-1.392-1.18-1.844-1.18-1.844h-1.222s.05.678 1.7 2.61z"/></svg>`,
  },
  {
    key: 'docker',
    hosts: ['hub.docker.com', 'docker.com'],
    title: 'Docker Hub',
    bg: '#1d63ed',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M20.5 5A2.5 2.5 0 0 0 18 7.5 2.5 2.5 0 0 0 15.5 5H12v2a3 3 0 0 0 3 3h1.5v1.5H15A4.5 4.5 0 0 1 10.5 7V5H4a4 4 0 0 0-4 4v6a4 4 0 0 0 4 4h11a4 4 0 0 0 4-4v-5h2a3 3 0 0 0 3-3V5Z"/></svg>`,
  },
  {
    key: 'npm',
    hosts: ['npmjs.com'],
    title: 'npm',
    bg: '#cb3837',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M1.763 0C.786 0 0 .786 0 1.763v20.474C0 23.214.786 24 1.763 24h20.474c.977 0 1.763-.786 1.763-1.763V1.763C24 .786 23.214 0 22.237 0zM5.13 5.323l13.837.019-.009 13.836h-3.464l.01-10.382h-3.456L12.04 19.17H5.113z"/></svg>`,
  },
  {
    key: 'taobao',
    hosts: ['taobao.com', 'tmall.com'],
    title: '淘宝',
    bg: 'linear-gradient(145deg, #ff7a00 0%, #ff5000 100%)',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M21.3099 9.9008c.5285 0 .9584.4284.9584.9589 0 .5276-.4299.958-.9584.958-.5276 0-.9585-.4304-.9585-.958 0-.5305.4309-.959.9585-.959zm2.3899 3.0462h-10.408v-.9595h4.15V9.7591h-2.8869v-.768h2.8868v-.9234h-2.508v.2034h-1.6418V5.3733h1.6418v.3497c.4945-.0607 1.463-.1814 2.5175-.2956v-.8257h1.8522v.6408c.9249-.0807 1.753-.1312 2.211-.1112 1.489.0716 2.4449.2816 2.485 1.273.0356.989-1.4244 1.9043-1.4244 1.9043l-.4509-.4338v.1929h-2.8116v.9233h3.229v.768h-3.229v2.2285h4.3873v.9595zM21.5259 7.299l-.0115-.0115s1.3722-.7595.3427-1.272c-.8633-.43-5.5346.3056-6.9234.6257v.6578h6.5922zM1.8822 6.4166c.5515 0 .9985-.449.9985-1 0-.5531-.447-.9995-.9985-.9995a.9984.9984 0 00-1.001.9995c0 .551.4463 1 1.001 1zm3.4094-.8596c.252-.4364.3717-.7195.3717-.7195l-1.466-.4123S3.6068 6.3546 2.5527 7.253c0 0 1.0195.5897 1.0095.5732a9.6444 9.6444 0 00.782-.8793c.2345-.1017.4585-.198.6794-.2876-.2715.487-.7094 1.219-1.1478 1.6809l.6178.5385s.4198-.4033.8792-.8907h.5246v.8993H3.8557v.7204h2.0416v1.7235c-.025 0-.0521 0-.0782-.002-.224-.0106-.5751-.0476-.7124-.265-.1678-.2636-.044-.7496-.0346-1.0457H3.6608l-.0496.026s-.517 2.3142 1.489 2.2621c1.8793.0521 2.9544-.523 3.4725-.9178l.2064.7645 1.1583-.4825-.785-1.9183-.941.292.1764.6574c-.2415.1809-.518.3157-.8187.4134V9.6076h1.995v-.7204h-1.995v-.8993h2.003v-.72h-3.557c.2565-.3111.4589-.5982.5095-.78L5.9058 6.32c2.6603-.9519 4.1408-.7886 4.1278.773v4.1128s.1568 1.4124-1.461 1.3107l-.8757-.188-.207.8307s3.7822 1.0812 4.0913-1.8246c.3096-2.9058-.0767-4.7576-.0767-4.7576s-.3451-2.6824-6.213-1.02zM.0582 12.1534l1.5867.9905c1.0967-2.3813 1.0265-2.0657 1.302-2.92.2832-.8737.3453-1.54-.1362-2.023-.6172-.6197-.6844-.6773-1.6017-1.3582L.5487 7.8562l1.2164.7576s.8141.4153.4274 1.1903c-.3617.7375-2.1343 2.3493-2.1343 2.3493zm19.94 6.8484s-.0186.523-.6704.523c-.5892 0-.6363-.4113-.6363-.4113-.2485.2996-.6207.4549-1.0696.4549-.7606 0-1.2961-.5135-1.2961-1.2896 0-.786.5576-1.28 1.3983-1.28.3832 0 .725.1462.9258.4037.0066-.0706.0136-.1362.0136-.1968 0-.5622-.3092-.8127-1.01-.8127-.3382 0-.6659.0486-1.0136.1408.1107-.219.1924-.3793.2971-.4574.1202-.0972.4294-.1408.9419-.1408 1.269 0 1.742.4259 1.742 1.4279v1.2024c0 .3161.033.4359.3772.4359zm-1.3272-.745c0-.4815-.2555-.747-.6378-.747-.4043 0-.6668.2825-.6668.7595 0 .467.2775.7615.6533.7615.3882 0 .6513-.275.6513-.774zm5.2706-.501c0 1.1528-.6924 1.8271-1.7786 1.8271-1.0957 0-1.7766-.6743-1.7766-1.8271 0-1.1584.6809-1.8252 1.7766-1.8252 1.0862 0 1.7786.6719 1.7786 1.8252zm-1.0867 0c0-.8693-.237-1.2997-.692-1.2997-.4734 0-.6938.4304-.6938 1.2997 0 .8662.2204 1.299.6939 1.299.467 0 .6919-.4328.6919-1.299zm-7.1313-.0441c0 1.1703-.6534 1.8567-1.5767 1.8567-.4233 0-.8056-.1633-1.0466-.47 0 0-.1082.4264-.6618.4264-.6884 0-.6644-.523-.6644-.523.3868.0165.3758-.2145.3758-.436v-2.8862c0-.3552-.0742-.4795-.4269-.4865.0136-.1072.0777-.5376.6789-.5376.8156 0 .7615.9149.7615.9149v.786c.229-.268.5516-.3942.9905-.3942.9624 0 1.5697.6447 1.5697 1.7495zm-1.0937.0806c0-.8983-.2716-1.3557-.7616-1.3557-.4393 0-.74.3968-.74 1.1047v.3602c0 .7205.3152 1.1168.7631 1.1168.477 0 .7385-.4134.7385-1.226zm-3.2425-.0365c0 1.1528-.688 1.8271-1.7806 1.8271-1.0937 0-1.7726-.6743-1.7726-1.8271 0-1.1584.6789-1.8252 1.7726-1.8252 1.0927 0 1.7806.6719 1.7806 1.8252zm-1.0832 0c0-.8693-.236-1.2997-.6974-1.2997-.467 0-.6874.4304-.6874 1.2997 0 .8662.2205 1.299.6874 1.299.469 0 .6974-.4328.6974-1.299zm-5.9895-2.716c-.268.0782-.7901.0972-1.5516.0972-.925 0-1.5391-.039-1.8543-.039-.5195 0-.7254.1342-.9088.6592.3006-.1017.6729-.1087 1.1353-.1087.3512 0 .4108.0431.4108.2941V18.846c0 .2821.1178.6789.7255.6789.7104 0 .8346-.526.8346-.526-.3552-.007-.4248-.1313-.4248-.4865V15.952c0-.2675.1012-.2795.471-.2795.1252 0 .2094.007.2605.007.545 0 .6883-.1047.9018-.6398zm3.1303 3.962s-.018.523-.6664.523c-.556 0-.6403-.4113-.6403-.4113-.248.2996-.6207.4549-1.0656.4549-.7655 0-1.2996-.5135-1.2996-1.2896 0-.786.557-1.28 1.3993-1.28.3843 0 .7274.1462.9258.4037.0036-.0706.0106-.1362.0106-.1968 0-.5622-.3051-.8127-1.007-.8127-.3382 0-.6669.0486-1.015.1408.1131-.219.1923-.3793.2945-.4574.1293-.0972.4329-.1408.9469-.1408 1.265 0 1.746.4259 1.746 1.4279v1.2024c0 .3161.0276.4359.3708.4359zm-1.3262-.745c0-.4815-.2555-.747-.6378-.747-.4013 0-.6668.2825-.6668.7595 0 .467.279.7615.6513.7615.3893 0 .6533-.275.6533-.774z"/></svg>`,
  },
  {
    key: 'jd',
    hosts: ['jd.com'],
    title: '京东',
    bg: '#e1251b',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><text x="12" y="16.5" text-anchor="middle" font-size="12" font-weight="800" font-family="system-ui,-apple-system,sans-serif">JD</text></svg>`,
  },
  {
    key: 'xiaohongshu',
    hosts: ['xiaohongshu.com'],
    title: '小红书',
    bg: '#ff2442',
    fg: '#ffffff',
    darkFg: '#fb7185',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M22.405 9.879c.002.016.01.02.07.019h.725a.797.797 0 0 0 .78-.972.794.794 0 0 0-.884-.618.795.795 0 0 0-.692.794c0 .101-.002.666.001.777zm-11.509 4.808c-.203.001-1.353.004-1.685.003a2.528 2.528 0 0 1-.766-.126.025.025 0 0 0-.03.014L7.7 16.127a.025.025 0 0 0 .01.032c.111.06.336.124.495.124.66.01 1.32.002 1.981 0 .01 0 .02-.006.023-.015l.712-1.545a.025.025 0 0 0-.024-.036zM.477 9.91c-.071 0-.076.002-.076.01a.834.834 0 0 0-.01.08c-.027.397-.038.495-.234 3.06-.012.24-.034.389-.135.607-.026.057-.033.042.003.112.046.092.681 1.523.787 1.74.008.015.011.02.017.02.008 0 .033-.026.047-.044.147-.187.268-.391.371-.606.306-.635.44-1.325.486-1.706.014-.11.021-.22.03-.33l.204-2.616.022-.293c.003-.029 0-.033-.03-.034zm7.203 3.757a1.427 1.427 0 0 1-.135-.607c-.004-.084-.031-.39-.235-3.06a.443.443 0 0 0-.01-.082c-.004-.011-.052-.008-.076-.008h-1.48c-.03.001-.034.005-.03.034l.021.293c.076.982.153 1.964.233 2.946.05.4.186 1.085.487 1.706.103.215.223.419.37.606.015.018.037.051.048.049.02-.003.742-1.642.804-1.765.036-.07.03-.055.003-.112zm3.861-.913h-.872a.126.126 0 0 1-.116-.178l1.178-2.625a.025.025 0 0 0-.023-.035l-1.318-.003a.148.148 0 0 1-.135-.21l.876-1.954a.025.025 0 0 0-.023-.035h-1.56c-.01 0-.02.006-.024.015l-.926 2.068c-.085.169-.314.634-.399.938a.534.534 0 0 0-.02.191.46.46 0 0 0 .23.378.981.981 0 0 0 .46.119h.59c.041 0-.688 1.482-.834 1.972a.53.53 0 0 0-.023.172.465.465 0 0 0 .23.398c.15.092.342.12.475.12l1.66-.001c.01 0 .02-.006.023-.015l.575-1.28a.025.025 0 0 0-.024-.035zm-6.93-4.937H3.1a.032.032 0 0 0-.034.033c0 1.048-.01 2.795-.01 6.829 0 .288-.269.262-.28.262h-.74c-.04.001-.044.004-.04.047.001.037.465 1.064.555 1.263.01.02.03.033.051.033.157.003.767.009.938-.014.153-.02.3-.06.438-.132.3-.156.49-.419.595-.765.052-.172.075-.353.075-.533.002-2.33 0-4.66-.007-6.991a.032.032 0 0 0-.032-.032zm11.784 6.896c0-.014-.01-.021-.024-.022h-1.465c-.048-.001-.049-.002-.05-.049v-4.66c0-.072-.005-.07.07-.07h.863c.08 0 .075.004.075-.074V8.393c0-.082.006-.076-.08-.076h-3.5c-.064 0-.075-.006-.075.073v1.445c0 .083-.006.077.08.077h.854c.075 0 .07-.004.07.07v4.624c0 .095.008.084-.085.084-.37 0-1.11-.002-1.304 0-.048.001-.06.03-.06.03l-.697 1.519s-.014.025-.008.036c.006.01.013.008.058.008 1.748.003 3.495.002 5.243.002.03-.001.034-.006.035-.033v-1.539zm4.177-3.43c0 .013-.007.023-.02.024-.346.006-.692.004-1.037.004-.014-.002-.022-.01-.022-.024-.005-.434-.007-.869-.01-1.303 0-.072-.006-.071.07-.07l.733-.003c.041 0 .081.002.12.015.093.025.16.107.165.204.006.431.002 1.153.001 1.153zm2.67.244a1.953 1.953 0 0 0-.883-.222h-.18c-.04-.001-.04-.003-.042-.04V10.21c0-.132-.007-.263-.025-.394a1.823 1.823 0 0 0-.153-.53 1.533 1.533 0 0 0-.677-.71 2.167 2.167 0 0 0-1-.258c-.153-.003-.567 0-.72 0-.07 0-.068.004-.068-.065V7.76c0-.031-.01-.041-.046-.039H17.93s-.016 0-.023.007c-.006.006-.008.012-.008.023v.546c-.008.036-.057.015-.082.022h-.95c-.022.002-.028.008-.03.032v1.481c0 .09-.004.082.082.082h.913c.082 0 .072.128.072.128V11.19s.003.117-.06.117h-1.482c-.068 0-.06.082-.06.082v1.445s-.01.068.064.068h1.457c.082 0 .076-.006.076.079v3.225c0 .088-.007.081.082.081h1.43c.09 0 .082.007.082-.08v-3.27c0-.029.006-.035.033-.035l2.323-.003c.098 0 .191.02.28.061a.46.46 0 0 1 .274.407c.008.395.003.79.003 1.185 0 .259-.107.367-.33.367h-1.218c-.023.002-.029.008-.028.033.184.437.374.871.57 1.303a.045.045 0 0 0 .04.026c.17.005.34.002.51.003.15-.002.517.004.666-.01a2.03 2.03 0 0 0 .408-.075c.59-.18.975-.698.976-1.313v-1.981c0-.128-.01-.254-.034-.38 0 .078-.029-.641-.724-.998z"/></svg>`,
  },
  {
    key: 'baidu',
    hosts: ['baidu.com'],
    title: '百度',
    bg: '#2932e1',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M9.154 0C7.71 0 6.54 1.658 6.54 3.707c0 2.051 1.171 3.71 2.615 3.71 1.446 0 2.614-1.659 2.614-3.71C11.768 1.658 10.6 0 9.154 0zm7.025.594C14.86.58 13.347 2.589 13.2 3.927c-.187 1.745.25 3.487 2.179 3.735 1.933.25 3.175-1.806 3.422-3.364.252-1.555-.995-3.364-2.362-3.674a1.218 1.218 0 0 0-.261-.03zM3.582 5.535a2.811 2.811 0 0 0-.156.008c-2.118.19-2.428 3.24-2.428 3.24-.287 1.41.686 4.425 3.297 3.864 2.617-.561 2.262-3.68 2.183-4.362-.125-1.018-1.292-2.773-2.896-2.75zm16.534 1.753c-2.308 0-2.617 2.119-2.617 3.616 0 1.43.121 3.425 2.988 3.362 2.867-.063 2.553-3.238 2.553-3.988 0-.745-.62-2.99-2.924-2.99zm-8.264 2.478c-1.424.014-2.708.925-3.323 1.947-1.118 1.868-2.863 3.05-3.112 3.363-.25.309-3.61 2.116-2.864 5.42.746 3.301 3.365 3.237 3.365 3.237s1.93.19 4.171-.31c2.24-.495 4.17.123 4.17.123s5.233 1.748 6.665-1.616c1.43-3.364-.808-5.109-.808-5.109s-2.99-2.306-4.736-4.798c-1.072-1.665-2.348-2.268-3.528-2.257zm-2.234 3.84l1.542.024v8.197H7.758c-1.47-.291-2.055-1.292-2.13-1.462-.072-.173-.488-.976-.268-2.343.635-2.049 2.447-2.196 2.447-2.196h1.81zm3.964 2.39v3.881c.096.413.612.488.612.488h1.614v-4.343h1.689v5.782h-3.915c-1.517-.39-1.59-1.465-1.59-1.465v-4.317zm-5.458 1.147c-.66.197-.978.708-1.05.928-.076.22-.247.78-.1 1.269.294 1.095 1.248 1.144 1.248 1.144h1.37v-3.34z"/></svg>`,
  },
  {
    key: 'duckduckgo',
    hosts: ['duckduckgo.com'],
    title: 'DuckDuckGo',
    bg: '#de5833',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 0C5.37 0 0 5.37 0 12s5.37 12 12 12 12-5.37 12-12S18.63 0 12 0zm0 .984C18.083.984 23.016 5.916 23.016 12S18.084 23.016 12 23.016.984 18.084.984 12C.984 5.917 5.916.984 12 .984zm0 .938C6.434 1.922 1.922 6.434 1.922 12c0 4.437 2.867 8.205 6.85 9.55-.237-.82-.776-2.753-1.6-6.052-1.184-4.741-2.064-8.606 2.379-9.813.047-.011.064-.064.03-.093-.514-.467-1.382-.548-2.233-.38a.06.06 0 0 1-.07-.058c0-.011 0-.023.011-.035.205-.286.572-.507.822-.64a1.843 1.843 0 0 0-.607-.335c-.059-.022-.059-.12-.006-.144.006-.006.012-.012.024-.012 1.749-.233 3.586.292 4.49 1.448.011.011.023.017.035.023 2.968.635 3.509 4.837 3.328 5.998a9.607 9.607 0 0 0 2.346-.576c.746-.286 1.008-.222 1.101-.053.1.193-.018.513-.28.81-.496.567-1.393 1.01-2.974 1.137-.546.044-1.029.024-1.445.006-.789-.035-1.339-.059-1.633.39-.192.298-.041.998 1.487 1.22 1.09.157 2.078.047 2.798-.034.643-.07 1.073-.118 1.172.069.21.402-.996 1.207-3.066 1.224-.158 0-.315-.006-.467-.011-1.283-.065-2.227-.414-2.816-.735a.094.094 0 0 1-.035-.017c-.105-.059-.31.045-.188.267.07.134.444.478 1.004.776-.058.466.087 1.184.338 2l.088-.016c.041-.009.087-.019.134-.025.507-.082.775.012.926.175.717-.536 1.913-1.294 2.03-1.154.583.694.66 2.332.53 2.99-.004.012-.017.024-.04.035-.274.117-1.783-.296-1.783-.511-.059-1.075-.26-1.173-.493-1.225h-.156c.006.006.012.018.018.03l.052.12c.093.257.24 1.063.13 1.26-.112.199-.835.297-1.284.303-.443.006-.543-.158-.637-.408-.07-.204-.103-.675-.103-.95a.857.857 0 0 1 .012-.216c-.134.058-.333.193-.397.281-.017.262-.017.682.123 1.149.07.221-1.518 1.164-1.74.99-.227-.181-.634-1.952-.459-2.67-.187.017-.338.075-.42.191-.367.508.093 2.933.582 3.248.257.169 1.54-.553 2.176-1.095.105.145.305.158.553.158.326-.012.782-.06 1.103-.158.192.45.423.972.613 1.388 4.47-1.032 7.803-5.037 7.803-9.82 0-5.566-4.512-10.078-10.078-10.078zm1.791 5.646c-.42 0-.678.146-.795.332-.023.047.047.094.094.07.14-.075.357-.161.701-.156.328.006.516.09.67.159l.023.01c.041.017.088-.03.059-.065-.134-.18-.332-.35-.752-.35zm-5.078.198a1.24 1.24 0 0 0-.522.082c-.454.169-.67.526-.67.76 0 .051.112.057.141.011.081-.123.21-.31.617-.478.408-.17.73-.146.951-.094.047.012.083-.041.041-.07a.989.989 0 0 0-.558-.211zm5.434 1.423a.651.651 0 0 0-.655.647.652.652 0 0 0 1.307 0 .646.646 0 0 0-.652-.647zm.283.262h.008a.17.17 0 0 1 .17.17c0 .093-.077.17-.17.17a.17.17 0 0 1-.17-.17c0-.09.072-.165.162-.17zm-5.358.076a.752.752 0 0 0-.758.758c0 .42.338.758.758.758s.758-.337.758-.758a.756.756 0 0 0-.758-.758zm.328.303h.01c.112 0 .2.089.2.2 0 .11-.088.197-.2.197a.195.195 0 0 1-.197-.198c0-.107.082-.194.187-.199z"/></svg>`,
  },
  {
    key: 'discord',
    hosts: ['discord.com'],
    title: 'Discord',
    bg: '#5865f2',
    fg: '#ffffff',
    darkFg: '#818cf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M20.317 4.3698a19.7913 19.7913 0 00-4.8851-1.5152.0741.0741 0 00-.0785.0371c-.211.3753-.4447.8648-.6083 1.2495-1.8447-.2762-3.68-.2762-5.4868 0-.1636-.3933-.4058-.8742-.6177-1.2495a.077.077 0 00-.0785-.037 19.7363 19.7363 0 00-4.8852 1.515.0699.0699 0 00-.0321.0277C.5334 9.0458-.319 13.5799.0992 18.0578a.0824.0824 0 00.0312.0561c2.0528 1.5076 4.0413 2.4228 5.9929 3.0294a.0777.0777 0 00.0842-.0276c.4616-.6304.8731-1.2952 1.226-1.9942a.076.076 0 00-.0416-.1057c-.6528-.2476-1.2743-.5495-1.8722-.8923a.077.077 0 01-.0076-.1277c.1258-.0943.2517-.1923.3718-.2914a.0743.0743 0 01.0776-.0105c3.9278 1.7933 8.18 1.7933 12.0614 0a.0739.0739 0 01.0785.0095c.1202.099.246.1981.3728.2924a.077.077 0 01-.0066.1276 12.2986 12.2986 0 01-1.873.8914.0766.0766 0 00-.0407.1067c.3604.698.7719 1.3628 1.225 1.9932a.076.076 0 00.0842.0286c1.961-.6067 3.9495-1.5219 6.0023-3.0294a.077.077 0 00.0313-.0552c.5004-5.177-.8382-9.6739-3.5485-13.6604a.061.061 0 00-.0312-.0286zM8.02 15.3312c-1.1825 0-2.1569-1.0857-2.1569-2.419 0-1.3332.9555-2.4189 2.157-2.4189 1.2108 0 2.1757 1.0952 2.1568 2.419 0 1.3332-.9555 2.4189-2.1569 2.4189zm7.9748 0c-1.1825 0-2.1569-1.0857-2.1569-2.419 0-1.3332.9554-2.4189 2.1569-2.4189 1.2108 0 2.1757 1.0952 2.1568 2.419 0 1.3332-.946 2.4189-2.1568 2.4189Z"/></svg>`,
  },
  {
    key: 'reddit',
    hosts: ['reddit.com'],
    title: 'Reddit',
    bg: '#ff4500',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 0C5.373 0 0 5.373 0 12c0 3.314 1.343 6.314 3.515 8.485l-2.286 2.286C.775 23.225 1.097 24 1.738 24H12c6.627 0 12-5.373 12-12S18.627 0 12 0Zm4.388 3.199c1.104 0 1.999.895 1.999 1.999 0 1.105-.895 2-1.999 2-.946 0-1.739-.657-1.947-1.539v.002c-1.147.162-2.032 1.15-2.032 2.341v.007c1.776.067 3.4.567 4.686 1.363.473-.363 1.064-.58 1.707-.58 1.547 0 2.802 1.254 2.802 2.802 0 1.117-.655 2.081-1.601 2.531-.088 3.256-3.637 5.876-7.997 5.876-4.361 0-7.905-2.617-7.998-5.87-.954-.447-1.614-1.415-1.614-2.538 0-1.548 1.255-2.802 2.803-2.802.645 0 1.239.218 1.712.585 1.275-.79 2.881-1.291 4.64-1.365v-.01c0-1.663 1.263-3.034 2.88-3.207.188-.911.993-1.595 1.959-1.595Zm-8.085 8.376c-.784 0-1.459.78-1.506 1.797-.047 1.016.64 1.429 1.426 1.429.786 0 1.371-.369 1.418-1.385.047-1.017-.553-1.841-1.338-1.841Zm7.406 0c-.786 0-1.385.824-1.338 1.841.047 1.017.634 1.385 1.418 1.385.785 0 1.473-.413 1.426-1.429-.046-1.017-.721-1.797-1.506-1.797Zm-3.703 4.013c-.974 0-1.907.048-2.77.135-.147.015-.241.168-.183.305.483 1.154 1.622 1.964 2.953 1.964 1.33 0 2.47-.81 2.953-1.964.057-.137-.037-.29-.184-.305-.863-.087-1.795-.135-2.769-.135Z"/></svg>`,
  },
  {
    key: 'spotify',
    hosts: ['spotify.com', 'open.spotify.com'],
    title: 'Spotify',
    bg: '#1db954',
    fg: '#ffffff',
    darkFg: '#4ade80',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 0C5.4 0 0 5.4 0 12s5.4 12 12 12 12-5.4 12-12S18.66 0 12 0zm5.521 17.34c-.24.359-.66.48-1.021.24-2.82-1.74-6.36-2.101-10.561-1.141-.418.122-.779-.179-.899-.539-.12-.421.18-.78.54-.9 4.56-1.021 8.52-.6 11.64 1.32.42.18.479.659.301 1.02zm1.44-3.3c-.301.42-.841.6-1.262.3-3.239-1.98-8.159-2.58-11.939-1.38-.479.12-1.02-.12-1.14-.6-.12-.48.12-1.021.6-1.141C9.6 9.9 15 10.561 18.72 12.84c.361.181.54.78.241 1.2zm.12-3.36C15.24 8.4 8.82 8.16 5.16 9.301c-.6.179-1.2-.181-1.38-.721-.18-.601.18-1.2.72-1.381 4.26-1.26 11.28-1.02 15.721 1.621.539.3.719 1.02.419 1.56-.299.421-1.02.599-1.559.3z"/></svg>`,
  },
  {
    key: 'telegram',
    hosts: ['telegram.org', 'web.telegram.org', 't.me'],
    title: 'Telegram',
    bg: '#26a5e4',
    fg: '#ffffff',
    darkFg: '#38bdf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M11.944 0A12 12 0 0 0 0 12a12 12 0 0 0 12 12 12 12 0 0 0 12-12A12 12 0 0 0 12 0a12 12 0 0 0-.056 0zm4.962 7.224c.1-.002.321.023.465.14a.506.506 0 0 1 .171.325c.016.093.036.306.02.472-.18 1.898-.962 6.502-1.36 8.627-.168.9-.499 1.201-.82 1.23-.696.065-1.225-.46-1.9-.902-1.056-.693-1.653-1.124-2.678-1.8-1.185-.78-.417-1.21.258-1.91.177-.184 3.247-2.977 3.307-3.23.007-.032.014-.15-.056-.212s-.174-.041-.249-.024c-.106.024-1.793 1.14-5.061 3.345-.48.33-.913.49-1.302.48-.428-.008-1.252-.241-1.865-.44-.752-.245-1.349-.374-1.297-.789.027-.216.325-.437.893-.663 3.498-1.524 5.83-2.529 6.998-3.014 3.332-1.386 4.025-1.627 4.476-1.635z"/></svg>`,
  },
  {
    key: 'wikipedia',
    hosts: ['wikipedia.org'],
    title: 'Wikipedia',
    bg: '#ffffff',
    fg: '#18181b',
    darkFg: '#e4e4e7',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12.09 13.119c-.936 1.932-2.217 4.548-2.853 5.728-.616 1.074-1.127.931-1.532.029-1.406-3.321-4.293-9.144-5.651-12.409-.251-.601-.441-.987-.619-1.139-.181-.15-.554-.24-1.122-.271C.103 5.033 0 4.982 0 4.898v-.455l.052-.045c.924-.005 5.401 0 5.401 0l.051.045v.434c0 .119-.075.176-.225.176l-.564.031c-.485.029-.727.164-.727.436 0 .135.053.33.166.601 1.082 2.646 4.818 10.521 4.818 10.521l.136.046 2.411-4.81-.482-1.067-1.658-3.264s-.318-.654-.428-.872c-.728-1.443-.712-1.518-1.447-1.617-.207-.023-.313-.05-.313-.149v-.468l.06-.045h4.292l.113.037v.451c0 .105-.076.15-.227.15l-.308.047c-.792.061-.661.381-.136 1.422l1.582 3.252 1.758-3.504c.293-.64.233-.801.111-.947-.07-.084-.305-.22-.812-.24l-.201-.021c-.052 0-.098-.015-.145-.051-.045-.031-.067-.076-.067-.129v-.427l.061-.045c1.247-.008 4.043 0 4.043 0l.059.045v.436c0 .121-.059.178-.193.178-.646.03-.782.095-1.023.439-.12.186-.375.589-.646 1.039l-2.301 4.273-.065.135 2.792 5.712.17.048 4.396-10.438c.154-.422.129-.722-.064-.895-.197-.172-.346-.273-.857-.295l-.42-.016c-.061 0-.105-.014-.152-.045-.043-.029-.072-.075-.072-.119v-.436l.059-.045h4.961l.041.045v.437c0 .119-.074.18-.209.18-.648.03-1.127.18-1.443.421-.314.255-.557.616-.736 1.067 0 0-4.043 9.258-5.426 12.339-.525 1.007-1.053.917-1.503-.031-.571-1.171-1.773-3.786-2.646-5.71l.053-.036z"/></svg>`,
  },
  {
    key: 'stackoverflow',
    hosts: ['stackoverflow.com'],
    title: 'Stack Overflow',
    bg: '#f58025',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M15.725 0l-1.72 1.277 6.39 8.588 1.716-1.277L15.725 0zm-3.94 3.418l-1.369 1.644 8.225 6.85 1.369-1.644-8.225-6.85zm-3.15 4.465l-.905 1.94 9.702 4.517.904-1.94-9.701-4.517zm-1.85 4.86l-.44 2.093 10.473 2.201.44-2.092-10.473-2.203zM1.89 15.47V24h19.19v-8.53h-2.133v6.397H4.021v-6.396H1.89zm4.265 2.133v2.13h10.66v-2.13H6.154Z"/></svg>`,
  },
  {
    key: 'huggingface',
    hosts: ['huggingface.co'],
    title: 'Hugging Face',
    bg: '#ffd21e',
    fg: '#18181b',
    darkFg: '#facc15',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12.025 1.13c-5.77 0-10.449 4.647-10.449 10.378 0 1.112.178 2.181.503 3.185.064-.222.203-.444.416-.577a.96.96 0 0 1 .524-.15c.293 0 .584.124.84.284.278.173.48.408.71.694.226.282.458.611.684.951v-.014c.017-.324.106-.622.264-.874s.403-.487.762-.543c.3-.047.596.06.787.203s.31.313.4.467c.15.257.212.468.233.542.01.026.653 1.552 1.657 2.54.616.605 1.01 1.223 1.082 1.912.055.537-.096 1.059-.38 1.572.637.121 1.294.187 1.967.187.657 0 1.298-.063 1.921-.178-.287-.517-.44-1.041-.384-1.581.07-.69.465-1.307 1.081-1.913 1.004-.987 1.647-2.513 1.657-2.539.021-.074.083-.285.233-.542.09-.154.208-.323.4-.467a1.08 1.08 0 0 1 .787-.203c.359.056.604.29.762.543s.247.55.265.874v.015c.225-.34.457-.67.683-.952.23-.286.432-.52.71-.694.257-.16.547-.284.84-.285a.97.97 0 0 1 .524.151c.228.143.373.388.43.625l.006.04a10.3 10.3 0 0 0 .534-3.273c0-5.731-4.678-10.378-10.449-10.378M8.327 6.583a1.5 1.5 0 0 1 .713.174 1.487 1.487 0 0 1 .617 2.013c-.183.343-.762-.214-1.102-.094-.38.134-.532.914-.917.71a1.487 1.487 0 0 1 .69-2.803m7.486 0a1.487 1.487 0 0 1 .689 2.803c-.385.204-.536-.576-.916-.71-.34-.12-.92.437-1.103.094a1.487 1.487 0 0 1 .617-2.013 1.5 1.5 0 0 1 .713-.174m-10.68 1.55a.96.96 0 1 1 0 1.921.96.96 0 0 1 0-1.92m13.838 0a.96.96 0 1 1 0 1.92.96.96 0 0 1 0-1.92M8.489 11.458c.588.01 1.965 1.157 3.572 1.164 1.607-.007 2.984-1.155 3.572-1.164.196-.003.305.12.305.454 0 .886-.424 2.328-1.563 3.202-.22-.756-1.396-1.366-1.63-1.32q-.011.001-.02.006l-.044.026-.01.008-.03.024q-.018.017-.035.036l-.032.04a1 1 0 0 0-.058.09l-.014.025q-.049.088-.11.19a1 1 0 0 1-.083.116 1.2 1.2 0 0 1-.173.18q-.035.029-.075.058a1.3 1.3 0 0 1-.251-.243 1 1 0 0 1-.076-.107c-.124-.193-.177-.363-.337-.444-.034-.016-.104-.008-.2.022q-.094.03-.216.087-.06.028-.125.063l-.13.074q-.067.04-.136.086a3 3 0 0 0-.135.096 3 3 0 0 0-.26.219 2 2 0 0 0-.12.121 2 2 0 0 0-.106.128l-.002.002a2 2 0 0 0-.09.132l-.001.001a1.2 1.2 0 0 0-.105.212q-.013.036-.024.073c-1.139-.875-1.563-2.317-1.563-3.203 0-.334.109-.457.305-.454m.836 10.354c.824-1.19.766-2.082-.365-3.194-1.13-1.112-1.789-2.738-1.789-2.738s-.246-.945-.806-.858-.97 1.499.202 2.362c1.173.864-.233 1.45-.685.64-.45-.812-1.683-2.896-2.322-3.295s-1.089-.175-.938.647 2.822 2.813 2.562 3.244-1.176-.506-1.176-.506-2.866-2.567-3.49-1.898.473 1.23 2.037 2.16c1.564.932 1.686 1.178 1.464 1.53s-3.675-2.511-4-1.297c-.323 1.214 3.524 1.567 3.287 2.405-.238.839-2.71-1.587-3.216-.642-.506.946 3.49 2.056 3.522 2.064 1.29.33 4.568 1.028 5.713-.624m5.349 0c-.824-1.19-.766-2.082.365-3.194 1.13-1.112 1.789-2.738 1.789-2.738s.246-.945.806-.858.97 1.499-.202 2.362c-1.173.864.233 1.45.685.64.451-.812 1.683-2.896 2.322-3.295s1.089-.175.938.647-2.822 2.813-2.562 3.244 1.176-.506 1.176-.506 2.866-2.567 3.49-1.898-.473 1.23-2.037 2.16c-1.564.932-1.686 1.178-1.464 1.53s3.675-2.511 4-1.297c.323 1.214-3.524 1.567-3.287 2.405.238.839 2.71-1.587 3.216-.642.506.946-3.49 2.056-3.522 2.064-1.29.33-4.568 1.028-5.713-.624"/></svg>`,
  },
  {
    key: 'supabase',
    hosts: ['supabase.com'],
    title: 'Supabase',
    bg: '#1c1c1c',
    fg: '#3ecf8e',
    darkFg: '#3ecf8e',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M11.9 1.036c-.015-.986-1.26-1.41-1.874-.637L.764 12.05C-.33 13.427.65 15.455 2.409 15.455h9.579l.113 7.51c.014.985 1.259 1.408 1.873.636l9.262-11.653c1.093-1.375.113-3.403-1.645-3.403h-9.642z"/></svg>`,
  },
  {
    key: 'railway',
    hosts: ['railway.com', 'railway.app'],
    title: 'Railway',
    bg: '#0b0d0e',
    fg: '#ffffff',
    darkFg: '#e4e4e7',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M.113 10.27A13.026 13.026 0 000 11.48h18.23c-.064-.125-.15-.237-.235-.347-3.117-4.027-4.793-3.677-7.19-3.78-.8-.034-1.34-.048-4.524-.048-1.704 0-3.555.005-5.358.01-.234.63-.459 1.24-.567 1.737h9.342v1.216H.113v.002zm18.26 2.426H.009c.02.326.05.645.094.961h16.955c.754 0 1.179-.429 1.315-.96zm-17.318 4.28s2.81 6.902 10.93 7.024c4.855 0 9.027-2.883 10.92-7.024H1.056zM11.988 0C7.5 0 3.593 2.466 1.531 6.108l4.75-.005v-.002c3.71 0 3.849.016 4.573.047l.448.016c1.563.052 3.485.22 4.996 1.364.82.621 2.007 1.99 2.712 2.965.654.902.842 1.94.396 2.934-.408.914-1.289 1.458-2.353 1.458H.391s.099.42.249.886h22.748A12.026 12.026 0 0024 12.005C24 5.377 18.621 0 11.988 0z"/></svg>`,
  },
  {
    key: 'gitlab',
    hosts: ['gitlab.com'],
    title: 'GitLab',
    bg: '#fc6d26',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="m23.6004 9.5927-.0337-.0862L20.3.9814a.851.851 0 0 0-.3362-.405.8748.8748 0 0 0-.9997.0539.8748.8748 0 0 0-.29.4399l-2.2055 6.748H7.5375l-2.2057-6.748a.8573.8573 0 0 0-.29-.4412.8748.8748 0 0 0-.9997-.0537.8585.8585 0 0 0-.3362.4049L.4332 9.5015l-.0325.0862a6.0657 6.0657 0 0 0 2.0119 7.0105l.0113.0087.03.0213 4.976 3.7264 2.462 1.8633 1.4995 1.1321a1.0085 1.0085 0 0 0 1.2197 0l1.4995-1.1321 2.4619-1.8633 5.006-3.7489.0125-.01a6.0682 6.0682 0 0 0 2.0094-7.003z"/></svg>`,
  },
  {
    key: 'dribbble',
    hosts: ['dribbble.com'],
    title: 'Dribbble',
    bg: '#ea4c89',
    fg: '#ffffff',
    darkFg: '#f472b6',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 24C5.385 24 0 18.615 0 12S5.385 0 12 0s12 5.385 12 12-5.385 12-12 12zm10.12-10.358c-.35-.11-3.17-.953-6.384-.438 1.34 3.684 1.887 6.684 1.992 7.308 2.3-1.555 3.936-4.02 4.395-6.87zm-6.115 7.808c-.153-.9-.75-4.032-2.19-7.77l-.066.02c-5.79 2.015-7.86 6.025-8.04 6.4 1.73 1.358 3.92 2.166 6.29 2.166 1.42 0 2.77-.29 4-.814zm-11.62-2.58c.232-.4 3.045-5.055 8.332-6.765.135-.045.27-.084.405-.12-.26-.585-.54-1.167-.832-1.74C7.17 11.775 2.206 11.71 1.756 11.7l-.004.312c0 2.633.998 5.037 2.634 6.855zm-2.42-8.955c.46.008 4.683.026 9.477-1.248-1.698-3.018-3.53-5.558-3.8-5.928-2.868 1.35-5.01 3.99-5.676 7.17zM9.6 2.052c.282.38 2.145 2.914 3.822 6 3.645-1.365 5.19-3.44 5.373-3.702-1.81-1.61-4.19-2.586-6.795-2.586-.825 0-1.63.1-2.4.285zm10.335 3.483c-.218.29-1.935 2.493-5.724 4.04.24.49.47.985.68 1.486.08.18.15.36.22.53 3.41-.43 6.8.26 7.14.33-.02-2.42-.88-4.64-2.31-6.38z"/></svg>`,
  },
  {
    key: 'medium',
    hosts: ['medium.com'],
    title: 'Medium',
    bg: '#09090b',
    fg: '#ffffff',
    darkFg: '#e4e4e7',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M4.21 0A4.201 4.201 0 0 0 0 4.21v15.58A4.201 4.201 0 0 0 4.21 24h15.58A4.201 4.201 0 0 0 24 19.79v-1.093c-.137.013-.278.02-.422.02-2.577 0-4.027-2.146-4.09-4.832a7.592 7.592 0 0 1 .022-.708c.093-1.186.475-2.241 1.105-3.022a3.885 3.885 0 0 1 1.395-1.1c.468-.237 1.127-.367 1.664-.367h.023c.101 0 .202.004.303.01V4.211A4.201 4.201 0 0 0 19.79 0Zm.198 5.583h4.165l3.588 8.435 3.59-8.435h3.864v.146l-.019.004c-.705.16-1.063.397-1.063 1.254h-.003l.003 10.274c.06.676.424.885 1.063 1.03l.02.004v.145h-4.923v-.145l.019-.005c.639-.144.994-.353 1.054-1.03V7.267l-4.745 11.15h-.261L6.15 7.569v9.445c0 .857.358 1.094 1.063 1.253l.02.004v.147H4.405v-.147l.019-.004c.705-.16 1.065-.397 1.065-1.253V6.987c0-.857-.358-1.094-1.064-1.254l-.018-.004zm19.25 3.668c-1.086.023-1.733 1.323-1.813 3.124H24V9.298a1.378 1.378 0 0 0-.342-.047Zm-1.862 3.632c-.1 1.756.86 3.239 2.204 3.634v-3.634z"/></svg>`,
  },
  {
    key: 'producthunt',
    hosts: ['producthunt.com'],
    title: 'Product Hunt',
    bg: '#da552f',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M13.604 8.4h-3.405V12h3.405c.995 0 1.801-.806 1.801-1.801 0-.993-.805-1.799-1.801-1.799zM12 0C5.372 0 0 5.372 0 12s5.372 12 12 12 12-5.372 12-12S18.628 0 12 0zm1.604 14.4h-3.405V18H7.801V6h5.804c2.319 0 4.2 1.88 4.2 4.199 0 2.321-1.881 4.201-4.201 4.201z"/></svg>`,
  },
  {
    key: 'alibabacloud',
    hosts: ['aliyun.com', 'alibabacloud.com'],
    title: '阿里云',
    bg: '#ff6a00',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M3.996 4.517h5.291L8.01 6.324 4.153 7.506a1.668 1.668 0 0 0-1.165 1.601v5.786a1.668 1.668 0 0 0 1.165 1.6l3.857 1.183 1.277 1.807H3.996A3.996 3.996 0 0 1 0 15.487V8.513a3.996 3.996 0 0 1 3.996-3.996m16.008 0h-5.291l1.277 1.807 3.857 1.182c.715.227 1.17.889 1.165 1.601v5.786a1.668 1.668 0 0 1-1.165 1.6l-3.857 1.183-1.277 1.807h5.291A3.996 3.996 0 0 0 24 15.487V8.513a3.996 3.996 0 0 0-3.996-3.996m-4.007 8.345H8.002v-1.804h7.995Z"/></svg>`,
  },
  {
    key: 'obsidian',
    hosts: ['obsidian.md'],
    title: 'Obsidian',
    bg: '#7c3aed',
    fg: '#ffffff',
    darkFg: '#a78bfa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M19.355 18.538a68.967 68.959 0 0 0 1.858-2.954.81.81 0 0 0-.062-.9c-.516-.685-1.504-2.075-2.042-3.362-.553-1.321-.636-3.375-.64-4.377a1.707 1.707 0 0 0-.358-1.05l-3.198-4.064a3.744 3.744 0 0 1-.076.543c-.106.503-.307 1.004-.536 1.5-.134.29-.29.6-.446.914l-.31.626c-.516 1.068-.997 2.227-1.132 3.59-.124 1.26.046 2.73.815 4.481.128.011.257.025.386.044a6.363 6.363 0 0 1 3.326 1.505c.916.79 1.744 1.922 2.415 3.5zM8.199 22.569c.073.012.146.02.22.02.78.024 2.095.092 3.16.29.87.16 2.593.64 4.01 1.055 1.083.316 2.198-.548 2.355-1.664.114-.814.33-1.735.725-2.58l-.01.005c-.67-1.87-1.522-3.078-2.416-3.849a5.295 5.295 0 0 0-2.778-1.257c-1.54-.216-2.952.19-3.84.45.532 2.218.368 4.829-1.425 7.531zM5.533 9.938c-.023.1-.056.197-.098.29L2.82 16.059a1.602 1.602 0 0 0 .313 1.772l4.116 4.24c2.103-3.101 1.796-6.02.836-8.3-.728-1.73-1.832-3.081-2.55-3.831zM9.32 14.01c.615-.183 1.606-.465 2.745-.534-.683-1.725-.848-3.233-.716-4.577.154-1.552.7-2.847 1.235-3.95.113-.235.223-.454.328-.664.149-.297.288-.577.419-.86.217-.47.379-.885.46-1.27.08-.38.08-.72-.014-1.043-.095-.325-.297-.675-.68-1.06a1.6 1.6 0 0 0-1.475.36l-4.95 4.452a1.602 1.602 0 0 0-.513.952l-.427 2.83c.672.59 2.328 2.316 3.335 4.711.09.21.175.43.253.653z"/></svg>`,
  },
  {
    key: 'cursor',
    hosts: ['cursor.com', 'cursor.sh'],
    title: 'Cursor',
    bg: '#09090b',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M11.503.131 1.891 5.678a.84.84 0 0 0-.42.726v11.188c0 .3.162.575.42.724l9.609 5.55a1 1 0 0 0 .998 0l9.61-5.55a.84.84 0 0 0 .42-.724V6.404a.84.84 0 0 0-.42-.726L12.497.131a1.01 1.01 0 0 0-.996 0M2.657 6.338h18.55c.263 0 .43.287.297.515L12.23 22.918c-.062.107-.229.064-.229-.06V12.335a.59.59 0 0 0-.295-.51l-9.11-5.257c-.109-.063-.064-.23.061-.23"/></svg>`,
  },
  {
    key: 'netflix',
    hosts: ['netflix.com'],
    title: 'Netflix',
    bg: '#09090b',
    fg: '#e50914',
    darkFg: '#ef4444',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="m5.398 0 8.348 23.602c2.346.059 4.856.398 4.856.398L10.113 0H5.398zm8.489 0v9.172l4.715 13.33V0h-4.715zM5.398 1.5V24c1.873-.225 2.81-.312 4.715-.398V14.83L5.398 1.5z"/></svg>`,
  },
  {
    key: 'steam',
    hosts: ['steampowered.com', 'store.steampowered.com'],
    title: 'Steam',
    bg: '#171a21',
    fg: '#ffffff',
    darkFg: '#93c5fd',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M11.979 0C5.678 0 .511 4.86.022 11.037l6.432 2.658c.545-.371 1.203-.59 1.912-.59.063 0 .125.004.188.006l2.861-4.142V8.91c0-2.495 2.028-4.524 4.524-4.524 2.494 0 4.524 2.031 4.524 4.527s-2.03 4.525-4.524 4.525h-.105l-4.076 2.911c0 .052.004.105.004.159 0 1.875-1.515 3.396-3.39 3.396-1.635 0-3.016-1.173-3.331-2.727L.436 15.27C1.862 20.307 6.486 24 11.979 24c6.627 0 11.999-5.373 11.999-12S18.605 0 11.979 0zM7.54 18.21l-1.473-.61c.262.543.714.999 1.314 1.25 1.297.539 2.793-.076 3.332-1.375.263-.63.264-1.319.005-1.949s-.75-1.121-1.377-1.383c-.624-.26-1.29-.249-1.878-.03l1.523.63c.956.4 1.409 1.5 1.009 2.455-.397.957-1.497 1.41-2.454 1.012H7.54zm11.415-9.303c0-1.662-1.353-3.015-3.015-3.015-1.665 0-3.015 1.353-3.015 3.015 0 1.665 1.35 3.015 3.015 3.015 1.663 0 3.015-1.35 3.015-3.015zm-5.273-.005c0-1.252 1.013-2.266 2.265-2.266 1.249 0 2.266 1.014 2.266 2.266 0 1.251-1.017 2.265-2.266 2.265-1.253 0-2.265-1.014-2.265-2.265z"/></svg>`,
  },
  {
    key: 'wechat',
    hosts: ['weixin.qq.com', 'wx.qq.com'],
    title: '微信',
    bg: '#07c160',
    fg: '#ffffff',
    darkFg: '#4ade80',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M8.691 2.188C3.891 2.188 0 5.476 0 9.53c0 2.212 1.17 4.203 3.002 5.55a.59.59 0 0 1 .213.665l-.39 1.48c-.019.07-.048.141-.048.213 0 .163.13.295.29.295a.326.326 0 0 0 .167-.054l1.903-1.114a.864.864 0 0 1 .717-.098 10.16 10.16 0 0 0 2.837.403c.276 0 .543-.027.811-.05-.857-2.578.157-4.972 1.932-6.446 1.703-1.415 3.882-1.98 5.853-1.838-.576-3.583-4.196-6.348-8.596-6.348zM5.785 5.991c.642 0 1.162.529 1.162 1.18a1.17 1.17 0 0 1-1.162 1.178A1.17 1.17 0 0 1 4.623 7.17c0-.651.52-1.18 1.162-1.18zm5.813 0c.642 0 1.162.529 1.162 1.18a1.17 1.17 0 0 1-1.162 1.178 1.17 1.17 0 0 1-1.162-1.178c0-.651.52-1.18 1.162-1.18zm5.34 2.867c-1.797-.052-3.746.512-5.28 1.786-1.72 1.428-2.687 3.72-1.78 6.22.942 2.453 3.666 4.229 6.884 4.229.826 0 1.622-.12 2.361-.336a.722.722 0 0 1 .598.082l1.584.926a.272.272 0 0 0 .14.047c.134 0 .24-.111.24-.247 0-.06-.023-.12-.038-.177l-.327-1.233a.582.582 0 0 1-.023-.156.49.49 0 0 1 .201-.398C23.024 18.48 24 16.82 24 14.98c0-3.21-2.931-5.837-6.656-6.088V8.89c-.135-.01-.27-.027-.407-.03zm-2.53 3.274c.535 0 .969.44.969.982a.976.976 0 0 1-.969.983.976.976 0 0 1-.969-.983c0-.542.434-.982.97-.982zm4.844 0c.535 0 .969.44.969.982a.976.976 0 0 1-.969.983.976.976 0 0 1-.969-.983c0-.542.434-.982.969-.982z"/></svg>`,
  },
  {
    key: 'weibo',
    hosts: ['weibo.com'],
    title: '微博',
    bg: '#e6162d',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M10.098 20.323c-3.977.391-7.414-1.406-7.672-4.02-.259-2.609 2.759-5.047 6.74-5.441 3.979-.394 7.413 1.404 7.671 4.018.259 2.6-2.759 5.049-6.737 5.439l-.002.004zM9.05 17.219c-.384.616-1.208.884-1.829.602-.612-.279-.793-.991-.406-1.593.379-.595 1.176-.861 1.793-.601.622.263.82.972.442 1.592zm1.27-1.627c-.141.237-.449.353-.689.253-.236-.09-.313-.361-.177-.586.138-.227.436-.346.672-.24.239.09.315.36.18.601l.014-.028zm.176-2.719c-1.893-.493-4.033.45-4.857 2.118-.836 1.704-.026 3.591 1.886 4.21 1.983.64 4.318-.341 5.132-2.179.8-1.793-.201-3.642-2.161-4.149zm7.563-1.224c-.346-.105-.57-.18-.405-.615.375-.977.42-1.804 0-2.404-.781-1.112-2.915-1.053-5.364-.03 0 0-.766.331-.571-.271.376-1.217.315-2.224-.27-2.809-1.338-1.337-4.869.045-7.888 3.08C1.309 10.87 0 13.273 0 15.348c0 3.981 5.099 6.395 10.086 6.395 6.536 0 10.888-3.801 10.888-6.82 0-1.822-1.547-2.854-2.915-3.284v.01zm1.908-5.092c-.766-.856-1.908-1.187-2.96-.962-.436.09-.706.511-.616.932.09.42.511.691.932.602.511-.105 1.067.044 1.442.465.376.421.466.977.316 1.473-.136.406.089.856.51.992.405.119.857-.105.992-.512.33-1.021.12-2.178-.646-3.035l.03.045zm2.418-2.195c-1.576-1.757-3.905-2.419-6.054-1.968-.496.104-.812.587-.706 1.081.104.496.586.813 1.082.707 1.532-.331 3.185.15 4.296 1.383 1.112 1.246 1.429 2.943.947 4.416-.165.48.106 1.007.586 1.157.479.165.991-.104 1.157-.586.675-2.088.241-4.478-1.338-6.235l.03.045z"/></svg>`,
  },
  {
    key: 'douban',
    hosts: ['douban.com'],
    title: '豆瓣',
    bg: '#007722',
    fg: '#ffffff',
    darkFg: '#4ade80',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M.51 3.06h22.98V.755H.51V3.06Zm20.976 2.537v9.608h-2.137l-1.669 5.76H24v2.28H0v-2.28h6.32l-1.67-5.76H2.515V5.597h18.972Zm-5.066 9.608H7.58l1.67 5.76h5.501l1.67-5.76ZM18.367 7.9H5.634v5.025h12.733V7.9Z"/></svg>`,
  },
];

export const DEFAULT_BO_SITES: BrowseokaySite[] = [
  // Row 1: Search & AI
  {title: 'Google', url: 'https://google.com', brandKey: 'google'},
  {title: 'ChatGPT', url: 'https://chatgpt.com', brandKey: 'openai'},
  {title: 'Claude', url: 'https://claude.ai', brandKey: 'claude'},
  {title: 'Gemini', url: 'https://gemini.google.com', brandKey: 'gemini'},
  {title: 'DeepSeek', url: 'https://chat.deepseek.com', brandKey: 'deepseek'},
  {title: '豆包', url: 'https://www.doubao.com', brandKey: 'doubao'},
  {
    type: 'folder',
    id: 'folder-ai-tools',
    title: 'AI 工具',
    url: '',
    children: [
      {title: 'Grok', url: 'https://grok.com', brandKey: 'grok'},
      {title: '通义千问', url: 'https://www.qianwen.com', brandKey: 'qianwen'},
      {title: 'Kimi', url: 'https://kimi.moonshot.cn', brandKey: 'kimi'},
      {
        title: 'Perplexity',
        url: 'https://www.perplexity.ai',
        brandKey: 'perplexity',
      },
    ],
  },
  // Row 2: Dev, Cloud & Workspace
  {title: 'GitHub', url: 'https://github.com', brandKey: 'github'},
  {title: 'Gmail', url: 'https://mail.google.com', brandKey: 'gmail'},
  {title: '飞书', url: 'https://www.feishu.cn', brandKey: 'feishu'},
  {title: 'Notion', url: 'https://notion.so', brandKey: 'notion'},
  {title: 'Figma', url: 'https://figma.com', brandKey: 'figma'},
  {title: '语雀', url: 'https://www.yuque.com', brandKey: 'yuque'},
  {
    type: 'folder',
    id: 'folder-cloud-dev',
    title: '云与开发',
    url: '',
    children: [
      {title: 'Vercel', url: 'https://vercel.com', brandKey: 'vercel'},
      {
        title: 'Cloudflare',
        url: 'https://dash.cloudflare.com',
        brandKey: 'cloudflare',
      },
      {
        title: '火山引擎',
        url: 'https://console.volcengine.com',
        brandKey: 'volcengine',
      },
      {
        title: '腾讯云',
        url: 'https://console.cloud.tencent.com',
        brandKey: 'tencentcloud',
      },
      {title: 'Linear', url: 'https://linear.app', brandKey: 'linear'},
    ],
  },
  // Row 3: Media & Community (20 slots + '+' tile = exact 3x7 single page)
  {title: 'YouTube', url: 'https://youtube.com', brandKey: 'youtube'},
  {title: '哔哩哔哩', url: 'https://www.bilibili.com', brandKey: 'bilibili'},
  {title: 'X', url: 'https://x.com', brandKey: 'x'},
  {title: '知乎', url: 'https://www.zhihu.com', brandKey: 'zhihu'},
  {title: '小红书', url: 'https://www.xiaohongshu.com', brandKey: 'xiaohongshu'},
  {title: '百度', url: 'https://www.baidu.com', brandKey: 'baidu'},
];

export const RECOMMENDED_SITES: BrowseokaySite[] = [
  {title: 'Browseokay', url: 'https://browseokay.okayok.ai', brandKey: 'browseokay'},
  {title: 'Notion', url: 'https://notion.so', brandKey: 'notion'},
  {title: 'Perplexity', url: 'https://www.perplexity.ai', brandKey: 'perplexity'},
  {title: 'Stripe', url: 'https://dashboard.stripe.com', brandKey: 'stripe'},
  {title: 'App Store', url: 'https://appstoreconnect.apple.com', brandKey: 'appstore'},
  {title: '腾讯视频', url: 'https://v.qq.com', brandKey: 'tencentvideo'},
  {title: '掘金', url: 'https://juejin.cn', brandKey: 'juejin'},
  {title: 'QQ邮箱', url: 'https://mail.qq.com', brandKey: 'qqmail'},
  {title: 'Google 翻译', url: 'https://translate.google.com', brandKey: 'translate'},
  {title: 'Docker Hub', url: 'https://hub.docker.com', brandKey: 'docker'},
  {title: 'npm', url: 'https://www.npmjs.com', brandKey: 'npm'},
  {title: '淘宝', url: 'https://www.taobao.com', brandKey: 'taobao'},
  {title: '京东', url: 'https://www.jd.com', brandKey: 'jd'},
  {title: '小红书', url: 'https://www.xiaohongshu.com', brandKey: 'xiaohongshu'},
  {title: '百度', url: 'https://www.baidu.com', brandKey: 'baidu'},
];

const KNOWN_SITE_TITLES: Record<string, string> = {
  'browseokay.okayok.ai': 'Browseokay',
  'qianwen.com': '通义千问',
  'tongyi.aliyun.com': '通义千问',
  'doubao.com': '豆包',
  'grok.com': 'Grok',
  'perplexity.ai': 'Perplexity',
  'console.volcengine.com': '火山引擎',
  'volcengine.com': '火山引擎',
  'console.cloud.tencent.com': '腾讯云',
  'cloud.tencent.com': '腾讯云',
  'mail.google.com': 'Gmail',
  'yuque.com': '语雀',
  'feishu.cn': '飞书',
  'bilibili.com': '哔哩哔哩',
  'zhihu.com': '知乎',
  'juejin.cn': '掘金',
  'baidu.com': '百度',
  'taobao.com': '淘宝',
  'jd.com': '京东',
  'xiaohongshu.com': '小红书',
  'mail.qq.com': 'QQ邮箱',
  'v.qq.com': '腾讯视频',
  'youku.com': '优酷',
  'translate.google.com': 'Google 翻译',
  'hub.docker.com': 'Docker Hub',
  'npmjs.com': 'npm',
  'dashboard.stripe.com': 'Stripe',
  'stripe.com': 'Stripe',
  'appstoreconnect.apple.com': 'App Store',
  'chatgpt.com': 'ChatGPT',
  'openai.com': 'OpenAI',
  'claude.ai': 'Claude',
  'x.com': 'X',
  'twitter.com': 'X',
  'google.com': 'Google',
  'github.com': 'GitHub',
  'figma.com': 'Figma',
  'notion.so': 'Notion',
  'youtube.com': 'YouTube',
  'vercel.com': 'Vercel',
  'linear.app': 'Linear',
  'deepseek.com': 'DeepSeek',
  'chat.deepseek.com': 'DeepSeek',
  'dash.cloudflare.com': 'Cloudflare',
};

export function normalizeSiteUrl(raw: string): string {
  const cleaned = (raw || '').trim();
  if (!cleaned) {
    return '';
  }
  return /^[a-zA-Z][a-zA-Z\d+\-.]*:/.test(cleaned)
      ? cleaned
      : `https://${cleaned}`;
}

export function extractSiteHostname(rawUrl: string): string {
  try {
    const parsed = new URL(normalizeSiteUrl(rawUrl));
    return (parsed.hostname || '').toLowerCase().replace(/^www\./, '');
  } catch {
    return '';
  }
}

export function resolveBrandPreset(site: Pick<BrowseokaySite, 'url' | 'brandKey'>): BrandPreset | null {
  if (site.brandKey) {
    const byKey = BRAND_PRESETS.find(p => p.key === site.brandKey);
    if (byKey) {
      return byKey;
    }
  }
  const host = extractSiteHostname(site.url);
  if (!host) {
    return null;
  }
  return BRAND_PRESETS.find(
             preset => preset.hosts.some(
                 h => host === h || host.endsWith(`.${h}`))) ||
      null;
}

export interface SimpleIconMatch {
  slug: string;
  bg: string;
  fg: string;
  svgUrl: string;
}

// Full 3,477-brand Simple Icons catalog (slug:HEX) + domain overrides.
const SIMPLE_ICON_SLUGS_RAW = '1001tracklists:40AEF0,1and1:003D8F,1dot1dot1dot1:221E68,1panel:0854C1,1password:145FE4,2fas:EC1C24,2k:DD0700,30secondsofcode:5395FD,365datascience:000C1F,3m:FF0000,42:000000,4chan:006600,4d:004088,500px:222222,7zip:000000,99designs:FE5F50,9gag:000000,abb:FF000F,abbott:008FC7,abbvie:071D49,abdownloadmanager:897BFF,aboutdotme:333333,abstract:191A1B,abusedotch:00465B,academia:41454A,accenture:A100FF,accusoft:A9225C,accuweather:FF6600,acer:83B81A,acm:0085CA,acode:3499FE,actigraph:3A4259,activeloop:FFB746,activision:000000,activitypub:F1007E,actix:000000,actualbudget:6B46C1,acura:000000,ada:000000,adafruit:000000,adaway:B71C1C,adblock:F40D12,adblockplus:C70D2C,addydotio:19216C,adguard:68BC71,adidas:000000,adminer:34567C,adonisjs:5A45FF,adp:D0271D,adroll:0DBDFF,adventofcode:FFFF66,adyen:0ABF53,aegisauthenticator:005E9D,aeroflot:02458D,aeromexico:0B2343,afdian:946CE6,affine:1E96EB,aframe:EF2D5E,afterpay:B2FCE4,aftership:FF6B2B,agentskills:000000,agora:099DFD,aib:7F2B7B,aidungeon:000000,aiohttp:2C5BB4,aiqfome:7A1FA2,airasia:FF0000,airbnb:FF5A5F,airbrake:FFA500,airbus:00205B,airbyte:615EFF,aircall:00B388,aircanada:F01428,airchina:E30E17,airfrance:002157,airindia:DA0E29,airplayaudio:000000,airplayvideo:000000,airserbia:0E203F,airtable:18BFFF,airtel:E40000,airtransat:172B54,aisdk:000000,ajv:23C8D2,akamai:0096D6,akasaair:FF6300,akaunting:6DA252,akiflow:AF38F9,alacritty:F46D01,alamy:00FF7B,albertheijn:04ACE6,albumoftheyear:222222,alby:FFDF6F,alchemy:0C0C0E,aldinord:2490D7,aldisud:00005F,alfred:5C1F87,algolia:003DFF,algorand:000000,alibabacloud:FF6A00,alibabadotcom:FF6A00,alienware:541BAE,aliexpress:FF4747,alipay:1677FF,alist:70C6BE,allegro:FF5A00,alliedmodders:1578D3,alltrails:142800,almalinux:000000,alphaxiv:9A2036,alpinedotjs:8BC0D0,alpinelinux:0D597F,alternativeto:0289D5,alwaysdata:E9568E,amd:ED1C24,ameba:2D8C3C,americanairlines:0078D2,americanexpress:2E77BC,amg:000000,amp:005AF0,amul:ED1D24,ana:13448F,anaconda:44A833,analogue:1A1A1A,andela:173B3F,android:3DDC84,androidauto:3DDC84,androidstudio:3DDC84,angular:0F0F11,anichart:41B1EA,anilist:02A9FF,animalplanet:0073FF,animedotjs:000000,ankermake:88F387,anki:80C2EE,ansible:EE0000,answer:0033FF,ansys:FFB71B,anta:D70010,antdesign:0170FE,antena3:FF7328,antennapod:364FF3,anthropic:191919,antv:8B5DFF,anycubic:476695,anydesk:EF443B,anytype:FF6A7B,apache:D22128,apacheairflow:017CEE,apacheant:A81C7D,apachearrow:000000,apacheavro:30638E,apachecassandra:1287B1,apachecloudstack:2AA5DC,apachecordova:E8E8E8,apachecouchdb:E42528,apachedolphinscheduler:85CDF0,apachedoris:444FD9,apachedruid:29F1FB,apacheecharts:AA344D,apacheflink:E6526F,apachefreemarker:326CAC,apachegroovy:4298B8,apacheguacamole:578B34,apachehadoop:66CCFF,apachehbase:BE160C,apachehive:FDEE21,apachejmeter:D22128,apachekafka:231F20,apachekylin:F09D13,apachelucene:019B8F,apachemaven:C71A36,apachenetbeanside:1B6AC6,apachenifi:728E9B,apacheopenoffice:0E85CD,apacheparquet:50ABF1,apachepdfbox:34A5DA,apachepulsar:188FFF,apacherocketmq:D77310,apachesolr:D9411E,apachespark:E25A1C,apachestorm:225593,apachesuperset:20A6C9,apachetomcat:F8DC75,aparat:ED145B,apifox:F44A53,apmterminals:FF6441,apollographql:311C87,apostrophe:6236FF,appgallery:FF0000,appian:2322F0,appimage:739FB9,appium:EE376D,apple:000000,applearcade:000000,applemusic:FA243C,applenews:FD415E,applepay:000000,applepodcasts:9933CC,appletv:000000,appmanager:DCAF74,appsignal:21375A,appsmith:2A2F3D,appstore:0D96F6,appveyor:00B3E0,appwrite:FD366E,aqua:1904DA,aral:0063CB,arangodb:DDDF72,arc:FCBFBD,arcgis:2C7AC3,archicad:2D50A5,archiveofourown:990000,archlinux:1793D1,ardour:C61C3E,arduino:00878F,argo:EF7B4D,argos:DA291C,ariakit:007ACC,arkecosystem:C9292C,arlo:49B48A,arm:0091BD,armkeil:394049,arstechnica:FF4E00,artifacthub:417598,artixlinux:10A0CC,artstation:13AFF0,arxiv:B31B1B,asahilinux:A61200,asana:F06A6A,asciidoctor:E40046,asciinema:D40000,asda:68A51C,aseprite:7D929E,aspire:7455DD,assemblyscript:007ACC,asterisk:F68F1E,astonmartin:00665E,astra:5C2EDE,astral:261230,astro:BC52EE,asus:000000,atandt:009FDB,atari:E4202E,atlasos:1A91FF,atlassian:0052CC,atomgit:DA203E,auchan:D6180B,audacity:0000CC,audi:BB0A30,audible:F8991C,audiobookshelf:82612C,audioboom:007CE2,audiomack:FFA200,audiotechnica:000000,aurelia:ED2B88,autentique:3379F2,auth0:EB5424,authelia:113155,authentik:FD4B2D,autocad:E51050,autocannon:3BA4B7,autodesk:000000,autodeskmaya:37A5CC,autodeskrevit:186BFF,autohotkey:334455,autoit:5D83AC,automattic:3499CD,autoprefixer:DD3735,autozone:D52B1E,avajs:4B4B77,avaloniaui:165BFF,avast:FF7800,avianca:FF0000,avira:E02027,avm:E2001A,await:9973FF,awesomelists:FC60A8,awesomewm:535D6C,awwwards:222222,axios:5A29E4,axisbank:971A4D,b4x:14AECB,babel:F9DC3E,babelio:FBB91E,babylondotjs:BB464B,backblaze:E21E29,backbone:000000,backbonedotjs:0071B5,backendless:1D77BD,backstage:9BF0E1,backstage_casting:000000,badoo:783BF9,baidu:2932E1,bakalari:00A2E2,bamboo:0052CC,bambulab:00AE42,bandcamp:408294,bandlab:F12C18,bandrautomation:FF8800,bandsintown:00CEC8,bankofamerica:012169,barclays:00AEEF,baremetrics:6078FF,barmenia:009FE3,basecamp:1D2D35,baserow:5190EF,baseui:EDEDED,basicattentiontoken:80247B,bastyon:00A4FF,bat:31369E,bata:DD282E,battledotnet:4381C3,bazel:43A047,beatport:01FF95,beats:005571,beatsbydre:E01F3D,beatstars:EB0000,beekeeperstudio:FAD83B,behance:1769FF,beijingsubway:004A9D,bem:000000,bentley:333333,bento:768CFF,bentobox:F15541,bentoml:000000,bereal:000000,betfair:FFB80B,betterauth:FFFFFF,betterdiscord:3E82E5,betterstack:000000,bevy:232326,bigbasket:A5CD39,bigbluebutton:283274,bigcartel:222222,bigcommerce:121118,bilibili:00A1D6,billboard:000000,bim:EB1928,binance:F0B90B,bioconductor:1A81C2,biolink:000000,biome:60A5FA,bisecthosting:0D1129,bit:592EC1,bitbucket:0052CC,bitcoin:F7931A,bitcoincash:0AC18E,bitcoinsv:EAB300,bitcomet:F49923,bitdefender:ED1C24,bitly:EE6123,bitrise:683D87,bitsy:6767B2,bittorrent:050505,bitwarden:175DDC,bitwig:FF5A00,black:000000,blackberry:000000,blackmagicdesign:FFA200,blazemeter:CA2133,blazor:512BD4,blender:E87D0D,blibli:0072FF,blockbench:1E93D9,blockchaindotcom:121D33,blogger:FF5722,bloglovin:000000,blueprint:137CBD,bluesky:1185FE,bluesound:0F131E,bluetooth:0082FC,bmcsoftware:FE5000,bmw:0066B1,bnbchain:F0B90B,boardgamegeek:FF5100,boat:E20722,boehringeringelheim:00E47C,boeing:1D439C,bohemiainteractive:6BA539,bombardier:000000,bookalope:DC2829,bookbub:F44336,bookingdotcom:003A9A,bookmeter:64BC4B,bookmyshow:C4242B,bookstack:0288D1,boost:F7901E,boosty:F15F2C,boots:05054B,bootstrap:7952B3,borgbackup:00DD00,bosch:EA0016,bose:000000,botblecms:205081,boulanger:FD5300,bower:EF5734,box:0061D5,boxysvg:3584E3,braintree:000000,braintrust:000000,brandfetch:0084FF,brandfolder:40D1F5,brave:FB542B,braveorigin:000000,breaker:003DAD,brenntag:1A0033,brevo:0B996E,brex:212121,bricks:FFD54D,britishairways:2E5C99,broadcom:E31837,browserslist:FFD539,bruno:F4AA41,bsd:AB2B28,bspwm:2E2E2E,bt:6400AA,buddy:1A86FD,budibase:000000,buefy:7957D5,buffer:231F20,bugatti:000000,bugcrowd:F26822,buhl:023E84,buildkite:14CC80,builtbybit:2D87C3,bukalapak:E31E52,bulma:00D1B2,bun:000000,bungie:0075BB,bunnydotnet:FFAA49,bunq:3394D7,burgerking:D62300,burpsuite:FF6633,burton:000000,buymeacoffee:FFDD00,buysellads:EB4714,buzzfeed:EE3322,bvg:F0D722,byjus:813588,bytedance:3C8CFF,c:A8B9CC,cachet:7ED321,cachyos:00AA88,caddy:1F88C0,cadillac:000000,cafepress:58A616,cairographics:F39914,cairometro:C10C0C,caixabank:007EAE,cakephp:D33C43,caldotcom:292929,calendly:006BFF,calibreweb:45B29D,campaignmonitor:111324,camunda:FC5D0D,canonical:E95420,canvas:E72429,capacitor:119EFF,caprover:ED5B26,cardano:0133AD,cardmarket:012169,carlsberggroup:00321E,carrd:596CAF,carrefour:004E9F,carthrottle:FF9C42,carto:EB1510,cashapp:00C244,castbox:F55B23,castorama:0078D7,castro:00B265,caterpillar:FFCD11,cbc:E60505,cbs:033963,ccc:000000,ccleaner:CB2D29,cdprojekt:DC0D15,ce:000000,celery:37814A,celestron:F47216,centos:262577,ceph:EF5C55,cesium:6CADDF,chai:A30701,chainguard:4445E7,chainlink:375BD2,chakraui:1BB2A9,changedetection:3056D3,channel4:AAFF89,charles:F3F5F5,chartdotjs:FF6384,chartmogul:13324B,chase:117ACA,chatbot:0066FF,chatwoot:1F93FF,checkio:008DB6,checkmarx:54B848,checkmk:15D1A0,chedraui:E0832F,cheerio:E88C1F,chef:F09820,chemex:4D2B1A,chessdotcom:81B64C,chevrolet:CD9834,chianetwork:5ECE71,chinaeasternairlines:1A2477,chinarailway:FF2600,chinasouthernairlines:008BCB,chocolatey:80B5E3,chromatic:FC521F,chromewebstore:4285F4,chrysler:000000,chupachups:CF103E,cilium:F8C517,cinema4d:011A6A,cinnamon:DC682E,cinny:000000,circle:8669AE,circleci:343434,circuitverse:42B883,cirrusci:4051B5,cisco:1BA0D7,citrix:452170,citroen:DA291C,civicrm:81C459,civo:239DFF,clarifai:1955FF,claris:000000,clarivate:93FF9E,claude:D97757,claudecode:D97757,clerk:6C47FF,clevercloud:171C36,clickhouse:FFCC01,clickup:7B68EE,cline:18181B,clion:000000,clockify:03A9F4,clojure:5881D8,cloud66:3C72B9,cloudbees:1997B5,cloudcannon:407AFC,cloudera:F96702,cloudflare:F38020,cloudflarepages:F38020,cloudflareworkers:F38020,cloudfoundry:0C9ED5,cloudinary:3448C5,cloudnativebuild:F76945,cloudron:03A9F4,cloudsmith:2A6FE1,cloudways:2C39BD,clubforce:191176,clubhouse:FFE450,clyp:3CBDB1,cmake:064F8C,cncf:231F20,cnes:204F8C,cnet:E71D1D,cnn:CC0000,cobalt:FFFFFF,cocacola:D00013,cockpit:2A7AE2,cockroachlabs:6933FF,cocoapods:EE3322,cocos:55C2E1,coda:F46A54,codacy:222F29,codeberg:2185D0,codeblocks:41AD48,codebuddy:6C4DFF,codecademy:1F4056,codeceptjs:F6E05E,codechef:5B4638,codeclimate:000000,codecov:F01F7A,codecrafters:171920,codefactor:F44A6A,codeforces:1F8ACB,codefresh:08B1AB,codeigniter:EF4223,codemagic:F45E3F,codementor:003648,codemirror:D30707,codenewbie:9013FE,codeproject:FF9900,coder:090B0B,coderabbit:FF570A,codersrank:67A4AC,coderwall:3E8DCC,codesandbox:151515,codeship:004466,codesignal:1062FB,codestream:008C99,codewars:B1361E,codingame:F2BB13,codingninjas:DD6620,codio:4574E0,coffeescript:2F2625,coggle:9ED56B,coinbase:0052FF,coinmarketcap:17181B,collaboraonline:5C2983,comicfury:79BD42,comma:51FF00,commerzbank:FFCC33,commitlint:000000,commodore:1E2A4E,commonlisp:000000,commonworkflowlanguage:B5314C,compilerexplorer:67C52A,composer:885630,comptia:C8202F,comsol:368CCB,conan:6699CB,concourse:3398DC,condaforge:000000,conekta:0A1837,confluence:172B4D,construct3:00FFDA,consul:F24C53,contabo:00AAEB,contactlesspayment:000000,containerd:575757,contao:F47C00,contensis:37BFA7,contentful:2478CC,contentstack:E74C3D,continente:E31E24,contributorcovenant:5E0D73,conventionalcommits:FE5196,convertio:FF3333,convex:EE342F,cookiecutter:D4AA00,coolermaster:1E1E28,coolify:6B16ED,coop:00B1E7,copaairlines:0032A0,coppel:0266AE,cora:E61845,coreboot:000000,coreldraw:000000,coronaengine:F96F29,coronarenderer:E6502A,corsair:231F20,couchbase:EA2328,counterstrike:000000,countingworkspro:2E3084,coursera:0056D2,coveralls:3F5767,coze:4D53E8,cpanel:FF6C2C,cplusplus:00599C,cplusplusbuilder:E62431,craftcms:E5422B,craftsman:D6001C,cratedb:009DC7,crayon:FF6A4C,creality:000000,createreactapp:09D3AC,creativecommons:ED592F,creativetechnology:000000,credly:FF6B00,crehana:4B22F4,crewai:FF5A50,crewunited:000000,criticalrole:000000,crowdin:2E3340,crowdsource:4285F4,crunchbase:0288D1,crunchyroll:FF5E00,cryengine:000000,cryptomator:49B04A,cryptpad:0087FF,crystal:000000,csdn:FC5531,css:663399,cssdesignawards:280FEE,cssmodules:000000,csswizardry:F43059,cts:E53236,cucumber:23D96C,cultura:1D2C54,curl:073551,curseforge:F16436,cursor:000000,customink:FA3C00,cyberdefenders:335EEA,cycling74:111111,cypress:69D3A7,cytoscapedotjs:F7DF1E,d:B03931,d3:F9A03C,dacia:646B52,daf:00529B,dailydotdev:CE3DF3,dailymotion:0A0A0A,daisyui:FFC63A,dapr:0D2192,darkreader:141E24,dart:0175C2,darty:EB1B23,daserste:001A4B,dash:008DE4,dash0:EA3D3B,dashlane:0E353D,dask:FC6E6B,dassaultsystemes:005386,databricks:FF3621,datacamp:03EF62,datadog:632CA6,datadotai:000000,datagrip:000000,dataiku:2AB1AC,datastax:000000,datefns:770C56,datev:9BD547,datocms:FF7751,datto:199ED9,davinciresolve:233A51,dazhongdianping:FF6633,dazn:F8F8F5,dbeaver:382923,dblp:004F9F,dcentertainment:0078F0,debian:A81D33,debridlink:264E70,decapcms:FF0082,decentraland:FF2D55,dedge:432975,deepcool:068584,deepgram:13EF93,deepin:007CFF,deepl:0F2B46,deepmind:4285F4,deepnote:3793EF,deepseek:5786FE,deezer:A238FF,deliveroo:00CCBC,dell:007DB8,delonghi:072240,delphi:E62431,delta:003366,deluge:094491,deno:000000,denodeploy:002633,denon:0B131A,dependabot:025E8C,dependencycheck:F78D0A,depositphotos:000000,derspiegel:E64415,deutschebahn:F01414,deutschebank:0018A8,deutschepost:FFCC00,deutschetelekom:E20074,deutschewelle:05B2FC,devbox:280459,devdotto:0A0A0A,developmentcontainers:2753E3,devexpress:FF7200,deviantart:05CC47,devpost:003E54,devrant:F99A66,devuan:004489,dgraph:E50695,dhl:FFCC00,diagramsdotnet:F08705,dialogflow:FF9800,diaspora:000000,dicebear:0284C7,dictionarydotcom:0049D7,dify:0033FF,digg:000000,digikeyelectronics:CC0000,digitalocean:0080FF,dinersclub:004C97,dior:000000,directus:263238,discogs:333333,discord:5865F2,discorddotjs:5865F2,discourse:000000,discover:FF6000,disqus:2E9FFF,disroot:50162D,distrobox:4F433C,distrokid:231F20,django:092E20,dji:000000,dlib:008000,dlna:48A842,dlthub:59C1D5,dm:002878,dmm:000000,docker:6172FF,docsdotrs:000000,docsify:2ECE53,doctrine:FC6A31,docusaurus:3ECC5F,dodopayments:C6FE1E,dogecoin:C2A633,doi:FAB70C,dolby:000000,dolibarr:263C5C,dolphin:00AAFF,doordash:FF3008,dota2:BF2E1A,dotenv:ECD53F,dotnet:512BD4,douban:2D963D,doubanread:24D2C8,dovecot:54BCAB,dovetail:190041,downdetector:FF160A,doxygen:2C4AA8,dpd:DC0032,dragonframe:D4911E,draugiemdotlv:FF6600,dreamstime:50A901,dribbble:EA4C89,drizzle:C5F74F,drone:212121,drooble:19C4BE,dropbox:0061FF,drupal:0678BE,dsautomobiles:1D1717,dts:F98B2B,dtube:F01A30,ducati:CC0000,duckdb:FFF000,duckduckgo:DE5833,dungeonsanddragons:ED1C24,dunked:2DA9D7,dunzo:00D290,duolingo:58CC02,duplicati:1E3A8A,dvc:13ADC7,dwavesystems:008CD7,dwm:1177AA,dynatrace:1496FF,e:000000,e3:E73D2F,ea:000000,eac:000000,eagle:0072EF,easyeda:1765F6,easyjet:FF6600,ebay:E53238,ebox:BE2323,eclipseadoptium:FF1464,eclipseche:525C86,eclipseide:2C2255,eclipsejetty:FC390E,eclipsemosquitto:3C5280,eclipsevertdotx:782A90,ecosia:008009,ecovacs:1E384B,edeka:1B66B3,edgeimpulse:3B47C2,editorconfig:FEFEFE,edotleclerc:0066CC,educative:4951F5,edx:02262B,effect:FFFFFF,egghead:FCFBFA,egnyte:00968F,eight:0054FF,eightsleep:262729,ejs:B4CA65,elastic:005571,elasticcloud:005571,elasticsearch:005571,elasticstack:005571,elavon:0C2074,electron:47848F,electronbuilder:000000,electronfiddle:E79537,elegoo:2C3A83,element:0DBD8B,elementary:64BAFF,elementor:92003B,elevenlabs:000000,eleventy:222222,elgato:101010,elixir:8847B9,elk:EA9E44,elm:1293D8,elsevier:FF6C00,embarcadero:ED1F35,embark:000000,emberdotjs:E04E39,emby:52B54B,emirates:D71921,emlakjet:0AE524,endeavouros:7F7FFF,enpass:0D47A1,ens:0080BC,ente:00BC45,enterprisedb:FF3E00,envato:87E64B,envoyproxy:AC6199,epel:FC0000,epicgames:313131,epson:003399,equinixmetal:ED2224,eraser:EC2C40,ericsson:0082F0,erlang:A90533,erpnext:0089FF,esbuild:FFCF00,esea:0E9648,eslgaming:FFFF09,eslint:4B32C3,esotericsoftware:3FA9F5,esphome:18BCF2,espressif:E7352C,esri:000000,etcd:419EDA,ethereum:3C3C3D,ethers:2535A0,ethiopianairlines:648B1A,etihadairways:BD8B13,etsy:F16521,europeanunion:003399,eve:000000,eventstore:5AB552,evernote:00A82D,everydotorg:2BD7B0,excalidraw:6965DB,exercism:009CAB,exordo:DAA449,exoscale:DA291C,expedia:191E3B,expensify:0185FF,expertsexchange:00AAE7,expo:1C2024,express:0A0A0A,expressdotcom:000000,expressvpn:DA3940,eyeem:000000,f1:E10600,f5:E4002B,facebook:0866FF,facebookgaming:005FED,facebooklive:ED4242,faceit:FF5500,facepunch:EC1C24,fairphone:4495D1,faker:779B2E,falco:00AEC7,falcon:F0AD4E,fampay:FFAD00,fandango:FF7300,fandom:FA005A,fanfou:00CCFF,fantom:0928FF,farcaster:855DCD,fareharbor:0A6ECE,farfetch:000000,fastapi:009688,fastify:000000,fastlane:00F200,fastly:FF282D,fathom:9187FF,fauna:3A1AB6,favro:512DA8,fawry:FFD300,fcc:1C3664,fdroid:1976D2,fedex:4D148C,fedora:51A2DA,feedly:2BB24C,ferrari:D40000,ferrarinv:EB2E2C,ferretdb:042133,ffmpeg:007808,fi:00B899,fiat:941711,fidoalliance:FFBF3B,fifa:326295,fig:000000,figma:F24E1E,figshare:556472,fila:002D62,filament:FDAE4B,filedotio:3D3C9D,filen:000000,files:4285F4,filezilla:BF0000,fillout:FFC738,fineco:00549F,fing:009AEE,firebase:DD2C00,firefish:F07A5B,fireflyiii:CD5029,firefox:FF7139,firefoxbrowser:FF7139,fireship:EB844E,firewalla:C8332D,first:0066B3,fishaudio:9B90E8,fishshell:34C534,fitbit:00B0B9,fivem:F40552,fiverr:1DBF73,fizz:00D672,flashforge:000000,flask:3BABC3,flat:3481FE,flathub:000000,flatpak:4A90D9,flickr:0063DC,flightaware:19315B,flipboard:E12828,floatplane:00AEEF,flood:4285F4,floorp:5309E8,flower:F2B705,fluentbit:49BDA5,fluentd:0E83C8,fluke:FFC20E,flutter:02569B,flux:5468FF,fluxer:4641D9,flydotio:24175B,flyway:CC0200,fmod:000000,fnac:E1A925,folium:77B829,folo:FF5C00,fonoma:02B78F,fontawesome:538DD7,fontbase:3D03A7,fontforge:F2712B,foobar2000:000000,foodpanda:D70F64,ford:00274E,forgejo:FB923C,formbricks:00C4B8,formik:2563EB,formspree:E5122E,formstack:21B573,fortinet:EE3124,fortnite:000000,fortran:734F96,fossa:289E6D,fossilscm:548294,foundryvirtualtabletop:FE6A1F,foursquare:3333FF,fox:000000,foxtel:EB5205,fozzy:F15B29,framer:0055FF,framework:000000,framework7:EE350F,franprix:EC6237,frappe:0089FF,fraunhofergesellschaft:179C7D,freebsd:AB2B28,freecad:418FDE,freecodecamp:0A0A23,freedesktopdotorg:3B80AE,freelancer:29B2FE,freelancermap:00CFD6,freenas:343434,freenet:84BC34,freepik:1273EB,freetube:F04242,fresh:FFDB1E,freshrss:0062BE,frigate:000000,fritz:E2001A,frontendmentor:3F54A3,frontify:2D3232,fsharp:378BBA,fubo:C83D1E,fueler:09C9E3,fugacloud:242F4B,fujifilm:FB0020,fujitsu:FF0000,furaffinity:36566F,furrynetwork:2E75B4,fusionauth:F58320,futurelearn:DE00A5,fyle:FF2E63,g2:FF492C,g2a:F05F00,g2g:ED1C24,galaxus:000000,gamebanana:FCEF40,gamedeveloper:E60012,gamejolt:CCFF00,gameloft:000000,gamemaker:000000,gamescience:000000,gandi:6640FE,garmin:000000,garudalinux:8839EF,gatling:FF9E2A,gatsby:663399,gcore:FF4C00,gdal:5CAE58,geeksforgeeks:2F8D46,generalelectric:0870D8,generalmotors:0170CE,genius:FFFF64,gentoo:54487A,geocaching:00874D,geode:8D7ACF,geopandas:139C5A,gerrit:EEEEEE,getx:8A2BE2,ghost:15171A,ghostery:00AEF0,ghostfolio:36CFCC,ghostty:3551F3,gimp:8C8073,gin:008ECF,giphy:FF6666,git:F03C2E,gitbook:BBDDE5,gitcode:DA203E,gitconnected:2E69AE,gitea:609926,gitee:C71D23,gitextensions:212121,gitforwindows:80B3FF,github:181717,githubactions:2088FF,githubcopilot:000000,githubpages:222222,githubsponsors:EA4AAA,gitignoredotio:204ECF,gitkraken:179287,gitlab:FC6D26,gitlfs:F64935,gitpod:FFAE33,gitter:ED1965,glance:D9C38C,glass:FFCC00,glassdoor:00A162,gldotinet:636363,gleam:FFAFF3,glide:18BED4,glitch:3333FF,globus:CA6201,glovo:F2CC38,gltf:87C540,gmail:EA4335,gmx:1C449B,gnome:4A86CF,gnometerminal:241F31,gnu:A42E2B,gnubash:4EAA25,gnuemacs:7F5AB6,gnuicecat:002F5B,gnuprivacyguard:0093DD,gnusocial:A22430,go:00ADD8,gocd:94399E,godaddy:1BDBDB,godotengine:478CBF,godox:FF6600,gofundme:00B964,gogdotcom:86328A,gojek:00AA13,goland:000000,goldmansachs:7399C6,goodreads:1E1914,google:4285F4,googleadmob:EA4335,googleads:4285F4,googleadsense:4285F4,googleanalytics:E37400,googleappsscript:4285F4,googleassistant:4285F4,googleauthenticator:4285F4,googlebigquery:669DF6,googlebigtable:669DF6,googlecalendar:4285F4,googlecampaignmanager360:1E8E3E,googlecardboard:FF7143,googlecast:4285F4,googlechat:34A853,googlechrome:4285F4,googlechronicle:4285F4,googleclassroom:0F9D58,googlecloud:4285F4,googlecloudcomposer:4285F4,googlecloudspanner:4285F4,googlecloudstorage:AECBFA,googlecolab:F9AB00,googlecontaineroptimizedos:4285F4,googledataflow:AECBFA,googledataproc:AECBFA,googledisplayandvideo360:34A853,googledocs:4285F4,googledrive:4285F4,googleearth:4285F4,googleearthengine:4285F4,googlefonts:4285F4,googleforms:7248B9,googlegemini:8E75B2,googlehome:4285F4,googlejules:715CD7,googlekeep:FFBB00,googlelens:4285F4,googlemaps:4285F4,googlemarketingplatform:4285F4,googlemeet:00897B,googlemessages:1A73E8,googlenearby:4285F4,googlenews:174EA6,googlepay:4285F4,googlephotos:4285F4,googleplay:414141,googlepubsub:AECBFA,googlescholar:4285F4,googlesearchconsole:458CF5,googlesheets:34A853,googleslides:FBBC04,googlestreetview:FEC111,googlesummerofcode:F9AB00,googletagmanager:246FDB,googletasks:2684FC,googletranslate:4285F4,googletv:4285F4,gotomeeting:F68D2E,gplv3:BD0000,grab:00B14F,gradio:F97316,gradle:02303A,gradleplaypublisher:82B816,grafana:F46800,grammarly:027E6F,grandfrais:ED2D2F,grapheneos:0053A3,graphite:000000,graphite_editor:473A3A,graphql:E10098,grav:221E1F,gravatar:1E8CBE,graylog:FF3633,greasyfork:670000,greatlearning:0E39A9,greenhouse:24A47F,greensock:88CE02,greptimedb:8322FF,griddotai:78FF96,gridsome:00A672,grocy:337AB7,groupme:00AFF0,groupon:53A318,grunt:FAA918,gsap:0AE448,gsk:F36633,gsma:DC002B,gsmarenadotcom:D50000,gstreamer:FF3131,gtk:7FE719,guangzhoumetro:C51935,guilded:F5C400,guitarpro:569FFF,gulp:CF4647,gumroad:FF90E8,gumtree:72EF36,gunicorn:499848,gurobi:EE3524,gusto:F45D48,gutenberg:000000,h2database:09476B,h3:1E54B7,habr:65A3BE,hackaday:1A1A1A,hackclub:EC3750,hackerearth:2C3454,hackernoon:00FE00,hackerone:494649,hackerrank:00EA64,hackmd:453AFF,hackster:2E9FE6,hackthebox:9FEF00,hal:B03532,handlebarsdotjs:000000,handm:E50010,handshake:D3FB52,handshake_protocol:000000,happycow:7C4EC4,haproxy:169BD6,harbor:60B932,harmonyos:000000,hashcat:FFFFFF,hashicorp:000000,hashnode:2962FF,haskell:5D4F85,hasura:1EB4D4,hatenabookmark:00A4DE,haveibeenpwned:030304,havells:ED1C24,haxe:EA8220,haystack:0EAF9C,hbo:000000,hbomax:000000,hcl:006BB6,hdfcbank:004B8D,headlessui:66E3FF,headphonezone:3C07FF,headspace:F47D31,hearth:A33035,hearthisdotat:000000,hedera:222222,hedgedoc:B51F08,helium:0ACF83,heliumbrowser:3450D1,helix:281733,hellofresh:99CC33,hellyhansen:DA2128,helm:0F1689,helpdesk:2FC774,helpscout:1292EE,hepsiemlak:E1251B,here:00AFAA,hermes:0091CD,heroicgameslauncher:4B93FF,heroui:000000,hetzner:D50C2D,hevy:000000,hexlet:116EF5,hexo:0E83CD,hey:5522FA,hibernate:59666C,hibob:E42C51,hilton:231F20,hiltonhotelsandresorts:1E4380,hitachi:E60027,hive:FF7A00,hive_blockchain:E31337,hivemq:FFC000,homarr:FA5252,homeadvisor:F68315,homeassistant:18BCF2,homeassistantcommunitystore:41BDF5,homebrew:FBB040,homebridge:491F59,homepage:009BD5,homify:7DCDA3,honda:E40521,honey:FF6801,honeybadger:EA5937,honeygain:F9C900,hono:E36002,honor:000000,hootsuite:FF4C46,hoppscotch:09090B,hostinger:673DE6,hotelsdotcom:EF3346,hotjar:FF3C00,hotwire:FFE801,houdini:FF4713,houzz:4DBC15,hp:0096D6,hsbc:DB0011,htc:A5CF4C,htcvive:00B2E3,html5:E34F26,htmlacademy:302683,htmx:3366CC,htop:009020,httpie:73DC8C,huawei:FF0000,hubspot:FF7A59,huggingface:FFD21E,hugo:FF4088,humblebundle:CC2929,humhub:1B8291,hungryjacks:D0021B,husqvarna:273A60,hyper:000000,hyperskill:8C5AFF,hyperx:E21836,hypit:DF3C68,hypothesis:BD1C2B,hyprland:58E1FF,hyundai:002C5E,i18next:26A69A,i3:52C0FF,iata:004E81,ibeacon:3D7EBB,iberia:D7192D,iced:3645FF,iceland:CC092F,icicibank:AE282E,icinga:06062C,icloud:3693F3,icomoon:825794,icon:31B8BB,iconfinder:1A1B1F,iconify:026C9C,iconjar:16A5F3,icons8:1FB141,icq:24FF00,ieee:00629B,ifixit:0071CE,ifood:EA1D2C,ifttt:000000,igdb:9147FF,ign:BF1313,iheartradio:C6002B,ikea:0058A3,iledefrancemobilites:67B4E7,ilovepdf:E5322D,imagedotsc:039CB2,imagej:00D8E0,imagetoolbox:60EA78,imdb:F5C518,imessage:34DA50,imgur:1BB76E,immer:00E7C3,immersivetranslate:EA4C89,immich:4250AF,imou:E89313,improvmx:2FBEFF,indeed:003A9B,indiansuperleague:ED2F21,indiehackers:0E2439,indieweb:FF0000,indigo:09009B,inductiveautomation:445C6D,inertia:9553E9,infiniti:020B24,infinityfree:7738C8,influxdb:22ADF6,infomaniak:0098FF,infoq:2C6CAF,infosys:007CC3,infracost:DB44B8,infuse:FF8000,ingress:783CBD,inkdrop:7A78D7,inkscape:000000,inoreader:1875F3,inquirer:F0DB4F,insomnia:4000BF,inspire:00E5FF,insta360:FFEE00,instacart:43B02A,instagram:FF0069,instapaper:1F1F1F,instatus:4EE3C2,instructables:FABF15,instructure:2A7BA0,intel:0071C5,intellijidea:000000,interactiondesignfoundation:2B2B2B,interactjs:2599ED,interbase:E62431,intercom:6AFDEF,intermarche:E2001A,internetarchive:666666,internetcomputer:3B00B9,intigriti:161A36,intuit:236CFF,invidious:00B6F0,invoiceninja:000000,iobroker:3399CC,ionic:3880FF,ionos:003D8F,ios:000000,iota:131F37,ipfs:65C2CB,iris:25313C,irobot:6CB86A,isc2:468145,isro:F58220,issuu:F36D5D,istio:466BB0,itchdotio:FA5C5C,iterm2:000000,itunes:FB5BC5,itvx:DEEB52,iveco:1554FF,jabber:CC0000,jaeger:66CFE3,jameson:004027,jamstack:F0047F,japanairlines:C00000,jasmine:8A4182,javascript:F7DF1E,jbl:FF3300,jcb:0B4EA2,jdoodle:FD5200,jeep:000000,jekyll:CC0000,jellyfin:00A4DC,jenkins:D24939,jest:C21325,jet:FBBA00,jetblue:001E59,jetbrains:000000,jetpackcompose:4285F4,jfrog:40BE46,jfrogpipelines:40BE46,jhipster:3E8ACC,jinja:7E0C1B,jio:0A2885,jira:0052CC,jirasoftware:0052CC,jitpack:000000,jitsi:97979A,johndeere:367C2B,joomla:5091CD,joplin:1071D3,jordan:000000,jouav:E1B133,jovian:0D61FF,jpeg:8A8A8A,jquery:0769AD,jrgroup:44AF35,jsdelivr:E84D3D,jsfiddle:0084FF,json:000000,jsonwebtokens:000000,jsr:F7DF1E,jss:F7DF1E,juce:8DC63F,juejin:007FFF,juke:6CD74A,julia:9558B2,junipernetworks:84B135,junit5:25A162,jupyter:F37626,just:000000,justeat:FF8000,justgiving:AD29B6,k3s:FFC61C,k6:7D64FF,kaggle:20BEFF,kagi:FFB319,kahoot:46178F,kaios:6F02B5,kakao:FFCD00,kakaotalk:FFCD00,kalilinux:557C94,kamailio:506365,kando:EACFCF,kaniko:FFA600,karakeep:000000,karlsruherverkehrsverbund:9B2321,kasasmart:4ACBD6,kashflow:E5426E,kaspersky:006D5C,katana:000000,kaufland:E10915,kde:1D99F3,kdeneon:3DC08D,kdenlive:527EB2,kdeplasma:1D99F3,kedro:FFC900,keenetic:009EE2,keepachangelog:E05735,keepassxc:6CAC4D,keeper:FFC700,keeweb:528BFF,kenmei:545C64,kentico:F05A22,keploy:FF914D,keras:D00000,keybase:33A0FF,keycdn:047AED,keycloak:4D4D4D,keystone:166BFF,kfc:F40027,khanacademy:14BF96,khronosgroup:CC3333,kia:05141F,kibana:005571,kicad:314CB0,kick:53FC19,kickstarter:05CE78,kik:82BC23,kimi:000000,kingstontechnology:000000,kinopoisk:FF5500,kinsta:5333ED,kirby:000000,kit:000000,kitsu:FD755C,kitty:000000,kiwix:000000,klarna:FFB3C7,kleinanzeigen:1D4B00,klm:00A1DE,klook:FF5722,knative:0865AD,knexdotjs:D26B38,knime:FDD800,knip:F56E0F,knowledgebase:9146FF,known:333333,koa:33333D,koc:F9423A,kodak:ED0000,kodi:17B2E7,kodular:4527A0,koenigsegg:000000,kofax:00558C,kofi:FF6433,komoot:6AA127,konami:B60014,kong:003459,kongregate:F04438,konva:0D83CD,koreader:00A89C,kotlin:7F52FF,koyeb:121212,kred:72BE50,krita:3BABFF,ktm:FF6600,ktor:087CFA,kuaishou:FF4906,kubernetes:326CE5,kubespray:3D647F,kubuntu:0079C1,kucoin:01BC8D,kueski:0075FF,kuma:290B53,kununu:FFC62E,kuula:4092B4,kx:101820,kyocera:DF0522,labex:2E7EEE,labview:FFDB00,lada:ED6B21,lamborghini:B6A272,langchain:7FC8FF,langchaincorporate:7FC8FF,langflow:000000,langgraph:7FC8FF,languagetool:45A1FC,lapce:3B82F6,laragon:0E83CD,laravel:FF2D20,laravelhorizon:405263,laravelnova:252D37,lastdotfm:D51007,lastpass:D32D27,latex:008080,launchpad:E95420,lazarus:000000,lazyvim:2E7DE9,lbry:2F9176,leaderprice:E50005,leaflet:199900,leagueoflegends:C28F2C,leanpub:262425,leetcode:FFA116,lefthook:FF1E1E,legacygames:144B9E,leica:E20612,lemmy:000000,lemonsqueezy:FFC233,lenovo:E2231A,lens:3D90CE,leptos:EF3939,lequipe:E42829,lerna:C084FC,leroymerlin:78BE20,leslibraires:CF4A0C,less:1D365D,letsencrypt:003A70,letterboxd:202830,levelsdotfyi:788B95,lg:A50034,liberadotchat:FF55DD,liberapay:F6C915,librariesdotio:337AB7,librarything:251A15,libreoffice:18A303,libreofficebase:7324A9,libreofficecalc:007C3C,libreofficedraw:CB6D30,libreofficeimpress:D0120D,libreofficemath:C10018,libreofficewriter:083FA6,libretranslate:1565C0,libretube:FF9699,librewolf:00ACFF,libuv:403C3D,lichess:000000,lidl:0050AA,lifx:000000,lightburn:57182D,lighthouse:F44B21,lightning:792EE5,limesurvey:14AE5C,line:00C300,lineageos:167C80,linear:5E6AD2,lining:C5242C,linkerd:2BEDA7,linkfire:FF3850,linksys:000000,linktree:43E55E,linkvertise:FF8114,linphone:FF5E00,lintcode:13B4FF,linux:FCC624,linuxcontainers:333333,linuxfoundation:003778,linuxmint:86BE43,linuxprofessionalinstitute:FDC300,linuxserver:DA3B8A,lionair:ED3237,liquibase:2962FF,listenhub:000000,listmonk:0055D4,lit:324FFF,litecoin:A6A9AA,literal:000000,litiengine:00A5BC,livechat:FF5100,livejournal:00B0EA,livekit:FFFFFF,livewire:4E56A6,llvm:262D3A,lmms:10B146,lmstudio:000000,lobsters:AC130D,local:51BB7B,localsend:008080,localxpose:6023C0,locust:B8EE4B,lodash:3492FF,logmein:45B6F2,logseq:85C8C8,logstash:005571,longhorn:5F224B,looker:4285F4,loom:625DF5,loop:F29400,loopback:3F5DFF,loops:FC5200,lootcrate:1E1E1E,lospec:EAEAEA,lotpolishairlines:11397E,lottiefiles:00DDB3,ltspice:900028,lua:000080,luanti:53AC56,luau:00A2FF,lubuntu:0068C8,lucia:5F57FF,lucid:282C33,lucide:F56565,ludwig:FFFFFF,lufthansa:05164D,lumen:E74430,lunacy:179DE3,luogu:5B9BD5,lutris:FF9900,lvgl:343839,lydia:0180FF,lyft:FF00BF,m5stack:0077C8,maas:E95420,macos:000000,macpaw:000000,macports:1E79E9,macys:E21A2C,magasinsu:E71B34,magic:6851FF,magisk:00AF9C,mahindra:DD052B,mailbox:ABE659,mailchimp:FFE01B,maildotcom:004788,maildotru:005FF9,mailgun:F06B66,mailtrap:22D172,mainwp:7FB100,majorleaguehacking:265A8F,make:6D00CC,makerbot:FF1E0D,malt:FC5757,malwarebytes:0D3ECC,mambaui:6D28D9,mamp:02749C,man:E40045,manageiq:EF2929,mangacollec:DA1F05,mangaupdates:FF8C15,manjaro:35BFA4,mantine:339AF0,mapbox:000000,mapillary:00AF66,maplibre:396CB2,maptiler:323357,mariadb:003545,mariadbfoundation:1F305F,markdown:000000,marko:CC0067,marriott:A70023,marvelapp:1FB6FF,maserati:0C2340,mastercard:EB001B,mastercomfig:009688,mastodon:6364FF,materialdesign:6750A4,materialdesignicons:2196F3,materialformkdocs:526CFE,matillion:19E57F,matomo:3152A0,matrix:000000,matterdotjs:4B5562,mattermost:0058CC,matternet:261C29,mautic:4E5E9E,max:525252,maxplanckgesellschaft:006C66,maytag:002E5F,mazda:101010,maze:000000,mcafee:C01818,mcdonalds:FBC817,mclaren:FF0000,mdblist:4284CA,mdbook:000000,mdnwebdocs:000000,mdx:1B1F24,mealie:E58325,mediafire:1299F3,mediamarkt:DF0000,mediapipe:0097A7,mediatek:EC9430,medibangpaint:00DBDE,medium:000000,medusa:000000,meetup:ED1C40,mega:D9272E,meilisearch:FF5CAA,meituan:FFD100,meizu:FF4132,mendeley:9D1620,mentorcruise:172E59,mercadopago:00B1EA,merck:007A73,mercurial:999999,mermaid:FF3670,messenger:0866FF,meta:0467DF,metaai:9844FF,metabase:509EE3,metacritic:000000,metafilter:065A8F,metager:F47216,metasploit:2596CD,meteor:DE4F4F,metro:EF4242,metrodelaciudaddemexico:F77E1C,metrodemadrid:255E9C,metrodeparis:003E95,mewe:17377F,mezmo:E9FF92,mg:FF0000,microbit:00ED00,microdotblog:FF8800,microeditor:2E3192,micropython:2B2728,microstation:62BB47,microstrategy:D9232E,midi:000000,migadu:0043CE,mihon:0058A0,mihoyo:4EA4DD,mikrotik:293239,milanote:31303A,milvus:00A1EA,minds:FED12F,mingww64:000000,mini:000000,minimax:E73562,minio:C72E49,mintlify:18E299,minutemailer:30B980,miraheze:FFFC00,miro:050038,misskey:A1CA03,mistralai:FA520F,mitsubishi:E60012,mix:FF8126,mixcloud:5000FF,mixpanel:7856FF,mlb:041E42,mlflow:0194E2,mobx:FF9955,mobxstatetree:FF7102,mocha:8D6748,mockserviceworker:FF6A33,modal:7FEE64,modelcontextprotocol:000000,modelscope:624AFF,modin:001729,modrinth:00AF5C,modx:102C53,mojeek:7AB93C,moleculer:3CAFCE,momenteo:5A6AB1,monero:FF6600,moneygram:DA291C,mongodb:47A248,mongoose:880000,mongoosedotws:F04D35,monica:2C2B29,monkeytie:1A52C2,monkeytype:E2B714,monogame:E73C00,monoprix:FB1911,monster:6D4C9F,monzo:14233C,moo:00945E,moodle:F98012,moonrepo:6F53F3,moonshotai:000000,moq:F4BE00,moqups:006BE5,morrisons:007531,moscowmetro:D9232E,motorola:E1140A,movistar:019DF4,mozilla:161616,mpv:691F69,mqtt:660066,msi:FF0000,msibusiness:9A8555,mta:0039A6,mtr:AC2E45,mubi:000000,mui:007FFF,muller:F46519,mullvad:294D73,multisim:57B685,mumble:000000,muo:C60D0D,mural:FF4B4B,musicbrainz:BA478F,mxlinux:000000,myanimelist:2E51A2,myget:0C79CE,myob:7B14EF,myshows:CC0000,myspace:030303,mysql:4479A1,n26:48AC98,n8n:FF91AC,namebase:0068FF,namecheap:DE3723,namemc:12161A,namesilo:031B4E,namuwiki:008275,nano:209CE9,nanostores:000000,napster:2259FF,nasa:E03C31,nationalgrid:00148C,nationalrail:003366,nativescript:65ADF1,natsdotio:27AAE1,naver:03C75A,nba:253B73,nbb:FF7100,nbc:222222,ndi:000000,ndr:0C1754,near:000000,nebula:2CADFE,nec:1414A0,nederlandsespoorwegen:003082,neo4j:4581C3,neon:34D59A,neovim:57A143,neptune:5B69C2,nestjs:E0234E,netapp:0067C5,netbsd:FF6600,netcup:056473,netdata:00AB44,neteasecloudmusic:D43C33,netflix:E50914,netgear:2C262D,netim:FE8427,netlify:000000,nette:3484D2,netto:FFE500,neutralinojs:F89901,newapi:A39AE6,newbalance:CF0A2C,newegg:E05E00,newgrounds:FDA238,newjapanprowrestling:FF160B,newpipe:CD201F,newrelic:1CE783,newyorktimes:000000,nexon:000000,nextbike:0046D7,nextbilliondotai:8D5A9E,nextcloud:0082C9,nextdns:007BFF,nextdoor:8ED500,nextdotjs:000000,nextflow:0DC09D,nextra:000000,nfc:002E5F,nfcore:24B064,nginx:009639,nginxproxymanager:F15833,ngrok:1F1E37,ngrx:BA2BD2,nhl:000000,nhost:0052CD,nicehash:FBC342,niconico:231815,nike:111111,nikon:FFE100,nim:FFE953,niri:D55C44,nissan:C3002F,nixos:5277C3,nobaralinux:000000,nodebb:1E5EBC,nodedotjs:5FA04E,nodegui:000000,nodemon:76D04B,nodered:8F0000,nokia:005AFF,nomad:00CA8E,norco:00FF00,nordicsemiconductor:00A9CE,nordvpn:4687FF,normalizedotcss:E3695F,norton:FFE01A,norwegian:D81939,note:000000,notebooklm:000000,notepadplusplus:90E59A,notesnook:000000,notion:000000,notist:333333,nounproject:000000,novu:000000,now:001211,npm:CB3837,nrwl:96D7E8,nsis:01B0F0,ntfy:317F6F,nubank:820AD1,nucleo:252B2D,nuget:004880,nuke:000000,numba:00A3E0,numpy:013243,nunjucks:1C4913,nushell:4E9A06,nutanix:024DA1,nuxt:00DC82,nvidia:76B900,nvm:F4DD4B,nx:0C0C0D,nxp:000000,nzxt:000000,o2:0050FF,obb:E40327,observable:353E58,obsidian:7C3AED,obsstudio:302E31,obtainium:D2BCFD,ocaml:EC6813,oceanbase:0181FD,oclc:007DBA,oclif:000000,octanerender:000000,octave:0790C0,octobercms:DB6A26,octoprint:13C100,octopusdeploy:2F93E0,oculus:1C1E20,odido:2C72FF,odin:3882D2,odnoklassniki:EE8208,odoo:714B67,odysee:EF1970,ohdear:FF3900,okcupid:0500BE,okta:007DC1,okx:000000,ollama:000000,omadacloud:10C1D0,omarchy:9ECE6A,oneplus:F5010C,onestream:000000,onlyfans:00AFF0,onlyoffice:444444,onnx:005CED,onstar:003D7D,oomol:0D1117,opel:F7FF14,open3d:000000,openaccess:F68212,openaigym:0081A5,openapiinitiative:6BA539,openbadges:073B5A,openbao:336D5C,openbsd:F2CA30,openbugbounty:F67909,opencage:1A8865,opencode:000000,opencollective:7FADF2,opencontainersinitiative:262261,opencritic:FC3E04,opencv:5C3EE8,openfaas:3B5EE9,opengl:5586A4,openhab:E64A19,openid:F78C40,openjdk:000000,openjsfoundation:0075C9,openlayers:1F6B75,openmediavault:5DACDF,openmined:ED986C,opennebula:0097C2,openproject:0770B8,openrouter:94A3B8,openscad:F9D72C,opensea:2081E2,opensearch:005EB8,opensourcehardware:0099B0,opensourceinitiative:3DA639,openssl:721412,openstack:ED1944,openstreetmap:7EBC6F,opensuse:73BA25,opentelemetry:000000,opentext:000000,opentofu:FFDA18,opentui:000000,openverse:FFE033,openvpn:EA7E20,openvsx:8B1FD6,openwrt:00B5E2,openzeppelin:4E5EE4,openzfs:2A667F,opera:FF1B2D,operagx:EE2950,opnsense:E44A20,oppo:2D683D,opsgenie:172B4D,opslevel:0A53E0,optimism:FF0420,optuna:002C76,orange:FF7900,orchardcore:41B670,orcid:A6CE39,oreilly:D3002D,org:77AA99,organicmaps:006C35,origin:F56C2D,ory:4F46E5,osano:7764FA,osf:2CB9F1,osgeo:4CB05B,oshkosh:E6830F,osmand:FF8800,osmc:17394A,osu:FF66AA,otto:D4021D,outline:000000,overcast:FC7E0F,overleaf:47A141,ovh:123F6D,owasp:000000,owncloud:041E42,oxc:00F7F1,oxygen:3A209E,oyo:EE2E24,p5dotjs:ED225D,packagist:F28D1A,packer:02A8EF,packt:F37143,paddle:FDDD35,paddlepaddle:0062B0,paddypower:004833,padlet:FF4081,pagekit:212121,pagerduty:06AC38,pagespeedinsights:4285F4,pagseguro:FFC801,palantir:101113,paloaltonetworks:F04E23,paloaltosoftware:83DA77,panasonic:0049AB,pandas:150458,pandoc:4093DA,pandora:224099,pangolin:F36118,pantheon:FFDC28,paperlessngx:17541F,paperspace:000000,paperswithcode:21CBCE,paradoxinteractive:101010,paramountplus:0064FF,paritysubstrate:282828,parrotsecurity:15E0ED,parsedotly:5BA745,passbolt:D40101,passport:34E27A,pastebin:02456C,patreon:000000,payback:003EB0,paychex:004B8D,payhip:5C6AC4,payloadcms:000000,payoneer:FF4800,paypal:002991,paysafe:5A28FF,paytm:20336B,pcgamingwiki:556DB3,pdm:AC75D7,pdq:231F20,peakdesign:1C1B1C,pearson:000000,peerlist:00AA45,peertube:F1680D,pegasusairlines:FDC43E,pelican:14A0C4,peloton:181A1D,penny:CD1414,penpot:000000,percy:9E66BF,perforce:4C00FF,perl:0073A1,perplexity:1FB8CD,persistent:FD5F07,personio:000000,petsathome:00AA28,peugeot:000000,pexels:05A081,pfsense:212121,phabricator:4A5F88,philipshue:0065D3,phoenixframework:FD4F00,phonepe:5F259F,phosphoricons:3C402B,photobucket:1C47CB,photocrowd:3DAD4B,photon:004480,photopea:18A497,php:777BB4,phpbb:009BDF,phpmyadmin:6C78AF,phpstorm:000000,pi:000000,piaggiogroup:000000,piapro:E4007B,picardsurgeles:2D4999,picartodottv:1DA456,picnic:E1171E,picpay:21C25E,picrew:FFBD16,picsart:C209C1,picxy:2E3192,pihole:96060C,pimcore:6428B4,pinboard:0000FF,pinescript:00B453,pinetwork:F4AF47,pingdom:FFF000,pinia:FFD859,pino:687634,pinterest:BD081C,pioneerdj:1A1928,pipecat:000000,piped:F84330,pipx:2CFFAA,pivotaltracker:517A9E,piwigo:FF7700,pix:77B6A8,pixabay:191B26,pixelfed:6366F1,pixiv:0096FA,pixlr:3EBBDF,pkgsrc:FF6600,plane:121212,planet:009DB1,planetscale:000000,plangrid:0085DE,platformdotsh:1A182A,platformio:F5822A,platzi:98CA3F,plausibleanalytics:5850EC,playcanvas:E05F2C,playerdotme:C0379A,playerfm:C8122A,playstation:0070D1,playstation2:003791,playstation3:003791,playstation4:003791,playstation5:003791,playstationportable:003791,playstationvita:003791,pleroma:FBA457,plesk:52BBE6,plex:EBAF00,plotly:7A76FF,plume:7C5CDF,pluralsight:F15B2A,plurk:FF574D,pm2:2B037A,pnpm:F69220,pocketbase:B8DBE4,pocketcasts:F43E37,podcastaddict:F4842D,podcastindex:F90000,podman:892CA0,poe:5D5CDE,poetry:60A5FA,polars:0075FF,polestar:000000,polkadot:E6007A,poly:EB3C00,polygon:7B3FE4,polymerproject:FF4470,polywork:543DE0,pomerium:6F43E7,pond5:000000,popos:48B9C7,porkbun:EF7878,porsche:B12B28,portableappsdotcom:818F95,portainer:13BEF9,portswigger:FF6633,posit:447099,postcss:DD3A0A,postgresql:4169E1,posthog:000000,postiz:612BD3,postman:FF6C37,postmates:FFDF18,powers:E74536,prdotco:0080FF,preact:673AB8,precommit:FAB040,prefect:070E10,prek:F54327,premid:7289DA,premierleague:360D3A,prepbytes:5A87C6,prestashop:DF0067,presto:5890FF,prettier:F7B93E,pretzel:1BB3A4,prevention:44C1C5,prezi:3181FF,primefaces:263238,primeng:DD0031,primereact:03C4E8,primevue:41B883,printables:FA6831,prisma:2D3748,prismic:5163BA,privatedivision:000000,privateinternetaccess:1E811F,probot:00B0D8,processingfoundation:006699,processon:067BEF,processwire:2480E6,producthunt:DA552F,progate:380953,progress:5CE500,prometheus:E6522C,pronounsdotpage:C71585,prosemirror:000000,prosieben:E6000F,proteus:1C79B3,protocolsdotio:4D9FE7,protodotio:34A7C1,proton:6D4AFF,protoncalendar:50B0E9,protondb:F50057,protondrive:EB508D,protonmail:6D4AFF,protonvpn:66DEB1,protools:7ACB10,protractor:ED163A,proxmox:E57000,pterodactyl:10539F,pubg:F4B942,publons:336699,pubmed:326599,pug:A86454,pulumi:8A3391,puma:242B2F,puppet:FFAE1A,puppeteer:40B5A4,purescript:14161A,purgecss:14161A,purism:2D2D2D,pushbullet:4AB367,pusher:300D4F,pwa:5A0FC8,pycharm:000000,pycqa:201B44,pydantic:E92063,pyg:3C2179,pypi:3775A9,pypy:193440,pyscaffold:005CA0,pysyft:F1BF7A,pytest:0A9EDC,python:3776AB,pythonanywhere:1D9FD7,pytorch:EE4C2C,pyup:9F55FF,qantas:E40000,qase:4F46DC,qatarairways:5C0D34,qbittorrent:2F67BA,qdrant:DC244C,qemu:FF6600,qgis:589632,qi:000000,qiita:55C500,qiskit:6929C4,qiwi:FF8C00,qlik:009848,qlty:66FAEC,qmk:333333,qnap:0C2E82,qodo:7968FA,qq:1EBAFC,qt:41CD52,quad9:DC205E,qualcomm:3253DC,qualtrics:00B4EF,qualys:ED2E26,quantcast:000000,quantconnect:F98309,quarkus:4695EB,quarto:39729E,quasar:050A14,qubesos:3874D8,quest:FB4F14,quickbooks:2CA01C,quicklook:0078D3,quicktime:1C69F0,quicktype:159588,quizlet:4255FF,quora:B92B27,qwant:282B2F,qwen:6950EF,qwik:AC7EF4,qwiklabs:F5CD0E,qzone:FECE00,r:276DC3,r3:EC1D24,rabbitmq:FF6600,racket:9F1D20,radar:007AFF,radarr:FFCB3D,radiantearth:469695,radiofrance:2B00E7,radixui:161618,radstudio:E62431,railway:0B0D0E,rainmeter:19519B,rainyun:DAD9D9,rakuten:BF0000,rakutenkobo:BF0000,ram:000000,rancher:0075A8,rapid:0055DA,rarible:FEDA03,rasa:5A17EE,raspberrypi:A22846,ratatui:000000,ravelry:EE6E62,ray:028CF0,raycast:FF6363,raylib:000000,razer:00FF00,razorpay:0C2451,rclone:3F79AD,react:61DAFB,reactbootstrap:41E0FD,reacthookform:EC5990,reactiveresume:000000,reactivex:B7178C,reactos:0088CC,reactquery:FF4154,reactrouter:CA4245,reacttable:FF4154,readdotcv:111111,readme:018EF5,readthedocs:000000,reason:DD4B39,reasonstudios:FFFFFF,recoil:3578E5,red:B32629,redash:FF7964,redbubble:E41321,redbull:DB0A40,redcandlegames:D23735,reddit:FF4500,redhat:EE0000,redhatopenshift:EE0000,redis:FF4438,redmine:B32024,redox:000000,redragon:E60012,redsys:DC7C26,redux:764ABC,reduxsaga:999999,redwoodjs:BF4722,reebok:E41D1B,refine:14141F,refinedgithub:9E95B7,reflex:6E56CF,rekaui:16A353,relay:F26B00,relianceindustrieslimited:D1AB66,remark:000000,remedyentertainment:D6001C,remix:000000,removedotbg:54616C,renault:FFCC33,render:000000,renovate:308BE3,renpy:FF7F7F,renren:217DC6,replicate:000000,replit:F26207,republicofgamers:FF0029,rescript:E6484F,rescuetime:161A3B,researchgate:00CCBB,resend:000000,resharper:000000,resurrectionremixos:000000,retool:3D3D3D,retroachievements:1065DF,retroarch:000000,retropie:CC0000,revanced:9ED5FF,revealdotjs:F2E142,revenuecat:F2545B,reverbnation:E43526,revoltdotchat:FF4655,revolut:191C1F,rewe:CC071E,rezgo:F76C00,rhinoceros:801010,rich:FAE742,rider:000000,rimacautomobili:0A222E,rime:000000,ring:1C9AD6,riotgames:EB0029,ripple:0085C0,riscv:283272,riseup:FF0000,ritzcarlton:000000,rive:1D1D1D,roadmapdotsh:000000,roamresearch:343A40,robinhood:CCFF00,roblox:000000,robloxstudio:00A2FF,roboflow:6706CE,robotframework:000000,rocket:D33847,rocketdotchat:F5455C,rocksdb:2A2A2A,rockstargames:FCAF17,rockwellautomation:CD163F,rockylinux:10B981,roku:662D91,roll20:E10085,rollbar:3569F3,rolldown:FF4100,rollsroyce:281432,rollupdotjs:EC4A3F,rook:2AC6EA,roon:2039F3,root:1ED3E4,rootme:000000,roots:525DDC,rootsbedrock:525DDC,rootssage:525DDC,ros:22314E,rossmann:C3002D,rotaryinternational:F7A81B,rottentomatoes:FA320A,roundcube:37BEFF,rsocket:EF0092,rss:FFA500,rstudioide:75AADB,rte:00A7B3,rtl:FA002E,rtlzwei:00BCF6,rtm:36474F,rubocop:000000,ruby:CC342D,rubygems:E9573F,rubymine:000000,rubyonrails:D30001,rubysinatra:000000,ruff:D7FF64,rumahweb:2EB4E3,rumble:85C742,rundeck:F73F39,runkeeper:001E62,runkit:491757,runrundotit:DB3729,rust:000000,rustdesk:024EFF,rustfs:0196D0,rxdb:8D1F89,ryanair:073590,rye:000000,s7airlines:C4D600,sabanci:004B93,safari:006CFF,sage:00D639,sagemath:3333FF,sahibinden:FFE800,sailfishos:053766,sailsdotjs:14ACC2,salla:BAF3E6,saltproject:57BCAD,samsclub:0067A0,samsung:1428A0,samsungpay:1428A0,sanfranciscomunicipalrailway:BA0C2F,sanic:FF0D68,sanity:0D0E12,saopaulometro:004382,sap:0FAAFF,sartorius:FFED00,sass:CC6699,sat1:047DA3,satellite:000000,saturn:EB680B,saucelabs:3DDC91,saudia:026938,scala:DC322F,scalar:1A1A1A,scaleway:4F0599,scan:004C97,scania:041E42,schneiderelectric:3DCD58,scikitlearn:F7931E,scilab:CD1925,scipy:8CAAE6,scopus:E9711C,scpfoundation:FFFFFF,scrapbox:06B632,scrapy:60A839,scratch:855CD6,screencastify:FF8282,scrimba:2B283A,scrollreveal:FFCB36,scrumalliance:009FDA,scrutinizerci:8A9296,scylladb:6CD5E7,seafile:FF9800,seagate:6EBE49,searxng:3050FF,seat:33302E,seatgeek:FF5B49,securityscorecard:7033FD,sefaria:212E50,sega:0089CF,selenium:43B02A,sellfy:21B352,semanticrelease:494949,semanticscholar:1857B6,semanticui:00B5AD,semanticuireact:35BDB2,semanticweb:005A9C,semaphoreci:19A974,semrush:FF642D,semver:3F4551,sencha:86BC40,sennheiser:000000,sensu:89C967,sentry:362D59,sepa:2350A9,sequelize:52B0E7,servbay:00103C,serverfault:E7282D,serverless:FD5750,session:000000,sessionize:1AB394,setapp:E6C3A5,setuptools:336790,sfml:8CC445,shadcnui:000000,shadow:0A0C0D,shanghaimetro:EC1C24,sharex:2885F1,sharp:99CC00,shazam:0088FF,shell:FFD500,shelly:4495D1,shenzhenmetro:009943,shieldsdotio:000000,shikimori:343434,shopee:EE4D2D,shopify:7AB55C,shopware:189EFF,shortcut:494BCB,showpad:2D2E83,showtime:B10000,showwcase:0A0D14,sidekiq:B1003E,sidequest:101227,siemens:009999,sifive:252323,signal:3B45FD,silverairways:D0006F,similarweb:092540,simkl:000000,simpleanalytics:FF4F64,simpleicons:111111,simpleiconscdn:111111,simplelocalize:222B33,simplelogin:EA319F,simplenote:3361CC,simplex:000000,sinaweibo:E6162D,singaporeairlines:F99F1C,singlestore:AA00FF,sitecore:EB1F1F,sitepoint:258AAF,siyuan:D23F31,skaffold:2AA2D6,skeleton:000000,sketch:F7B500,sketchfab:1CAAD9,sketchup:005F9E,skillshare:00FF84,skoda:0E3A2F,sky:0072C9,skypack:3167FF,slackware:000000,slashdot:026664,slickpic:FF880F,slides:E4637C,slideshare:008ED2,slint:2379F4,smart:D7E600,smartthings:15BFFF,smashingmagazine:E85C33,smoothcomp:000000,smrt:EE2E24,smugmug:6DB944,snapchat:FFFC00,snapcraft:E95420,snapdragon:C33139,sncf:CA0939,snort:F6A7AA,snowflake:29B5E8,snowpack:2E5E82,snyk:4C4A73,socialblade:B3382C,society6:000000,socket:C93CD7,socketdotio:010101,softcatala:BA2626,softpedia:002873,sogou:FB6022,solana:9945FF,solid:2C4F7C,solidity:363636,sololearn:149EF2,solus:5294E2,solveddotac:17CE3A,sonar:FD3456,sonarqubecloud:126ED3,sonarqubeforide:126ED3,sonarqubeserver:126ED3,sonarr:2596BE,sonatype:1B1C30,songkick:F80046,songoda:FC494A,sonicwall:FF791A,sonos:000000,sony:FFFFFF,soriana:D52B1E,soundcharts:0C1528,soundcloud:FF5500,sourceengine:F79A10,sourceforge:FF6600,sourcehut:000000,sourcetree:0052CC,southwestairlines:304CB2,spacemacs:9266CC,spaceship:394EFF,spacex:000000,spacy:09A3D5,sparkar:FF5C83,sparkasse:FF0000,sparkfun:E53525,sparkpost:FA6423,spdx:4398CC,speakerdeck:009287,spectrum:7B16FF,speedtest:141526,speedypage:1C71F9,sphinx:000000,spidermonkey:FFD681,spigotmc:ED8106,spine:FF4000,spinnaker:139BB4,splunk:000000,spoj:337AB7,spond:EE4353,spotify:1ED760,spotlight:352A71,spreadshirt:00B2A5,spreaker:F5C300,spring:6DB33F,spring_creators:000000,springboot:6DB33F,springsecurity:6DB33F,spyderide:8C0000,sqlalchemy:D71F00,sqlite:003B57,square:3E4348,squareenix:ED1C24,squarespace:000000,srgssr:AF001E,ssrn:154881,sst:E27152,stackbit:207BEA,stackblitz:1269D3,stackedit:606060,stackexchange:1E5397,stackhawk:00CBC6,stackoverflow:F58025,stackshare:0690FA,stadia:CD2640,staffbase:00A4FD,stagetimer:00A66C,standardjs:F3DF49,standardresume:2A3FFB,starbucks:006241,stardock:004B8D,starlingbank:6935D3,starship:DD0B78,startdotgg:2E75BA,startpage:6563FF,startrek:FFE200,starz:082125,statamic:FF269E,statista:001327,statuspage:172B4D,statuspal:4934BF,steam:000000,steamdb:000000,steamdeck:1A9FFF,steamworks:1E1E1E,steelseries:FF5200,steem:171FC9,steemit:06D6A9,steinberg:C90827,stellar:FDDA24,stencil:5530FF,stencyl:8E1C04,stimulus:77E8B9,stmicroelectronics:03234B,stockx:006340,stopstalk:536DFE,storyblok:09B3AF,storybook:FF4785,strapi:4945FF,strava:FC4C02,streamlabs:80F5D2,streamlit:FF4B4B,streamrunners:6644F8,stremio:685CEE,stripe:635BFF,strongswan:E00033,stryker:E74C3C,stubhub:003168,studio3t:17AF66,styledcomponents:DB7093,stylelint:263238,styleshare:212121,stylus:333333,subaru:013C74,sublimetext:FF9800,substack:FF6719,subtitleedit:CC2424,subversion:809CC9,suckless:1177AA,sui:4DA2FF,suitest:F06060,sumologic:000099,sumup:1E1C1C,suno:000000,sunrise:DA291C,supabase:3FCF8E,supercell:FFFFFF,supercrease:000000,supermicro:151F6D,superuser:38A1CE,surfshark:1EBFBF,surrealdb:FF00A0,surveymonkey:00BF6F,suse:0C322C,suzuki:E30613,svelte:FF3E00,svg:FFB13B,svgdotjs:FF0066,svgo:3E7FC1,svgtrace:F453C4,swagger:85EA2D,swarm:FFA633,sway:68751C,swc:F8C457,swift:F05138,swiggy:FC8019,swiper:6332F6,swisscows:000000,swr:000000,symantec:FDB511,symbolab:DB3F59,symfony:000000,symphony:0098FF,sympy:3B5526,syncthing:0891D1,synology:B5B5B6,system76:585048,tabelog:F2CC38,tablecheck:7935D2,tacobell:38096C,tado:FFA900,taichigraphics:000000,taichilang:000000,tails:56347C,tailscale:242424,tailwindcss:06B6D4,taipy:FF371A,taketwointeractivesoftware:000000,talend:FF6D70,talenthouse:000000,talos:FF7300,tamiya:000000,tampermonkey:00485B,tangled:000000,tanstack:ECE8D1,taobao:E94F20,tapas:FFCE00,target:CC0000,tarom:003366,tarteaucitron:F7D917,task:29BEB0,tasmota:1FA3EC,tata:486AAE,tauri:24C8D8,taxbuzz:ED8B0B,tcs:EE3984,teal:005149,teamcity:000000,teamspeak:4B69B6,teamviewer:050A52,techcrunch:029F00,ted:E62B1E,teepublic:4E64DF,teespring:ED2761,tekton:FD495C,tele5:FF00FF,telefonica:0066FF,telegram:26A5E4,telegraph:FAFAFA,telenor:00C8FF,telequebec:1343FB,temporal:000000,tencenthy:0052D9,tensorflow:FF6F00,teradata:F37440,teratail:F4C51C,termius:000000,terraform:844FBA,tesco:00539F,tesla:CC0000,testcafe:36B6E5,testin:007DD7,testinglibrary:E33332,testrail:65C179,tether:50AF95,textpattern:FFDA44,textual:FFFFFF,tga:0014FF,thangs:FFBC00,thanos:6D41FF,thealgorithms:00BCB4,theboringcompany:000000,theconversation:D8352A,thefinals:D31F3C,theguardian:052962,theirishtimes:000000,themighty:D0072A,themodelsresource:3A75BD,themoviedatabase:01B4E4,thenorthface:000000,theodinproject:A9792B,theplanetarysociety:000000,theregister:FF0000,thesoundsresource:39BE6B,thespritersresource:BE3939,thestorygraph:000000,thewashingtonpost:231F20,theweatherchannel:003399,thingiverse:248BFB,things:2473E7,thinkpad:EE2624,thirdweb:F213A4,threadless:0099FF,threads:000000,threedotjs:000000,threema:3FE669,thumbtack:009FD9,thunderbird:0A84FF,thunderstore:23FFB0,thurgauerkantonalbank:006D41,thymeleaf:005F0F,ticketmaster:026CDF,tickettailor:222432,ticktick:4772FA,tidal:000000,tidb:DC150B,tiddlywiki:111111,tide:4050FB,tidyverse:1A162D,tietoevry:063752,tiktok:000000,tildapublishing:FFA282,tile:000000,timescale:FDB515,tina:EC4815,tinder:FF6B6B,tindie:17AEB9,tinkercad:1477D1,tinygrad:FFFFFF,tinyletter:ED1C24,tistory:000000,tldraw:FAFAFA,tmux:1BB91F,todoist:E44332,toggl:FFDE91,toggltrack:E57CD8,tokio:000000,tokyometro:149DD3,toll:007A68,toml:9C4121,tomorrowland:000000,tomtom:DF1B12,ton:0098EA,topcoder:29A7DF,topdotgg:FF3366,toptal:3863A0,torbrowser:7D4698,torizon:FAAF00,torproject:7D4698,toshiba:FF0000,totvs:363636,tourbox:231F20,tower:00CAF4,toyota:EB0A1E,tplink:4ACBD6,tqdm:FFC107,traccar:000000,tradingview:131622,trae:32F08C,traefikmesh:9D0FB0,traefikproxy:24A1C1,trafficdotcv:635BFF,trailforks:FFCD00,trainerroad:DA291C,trakt:9F42C6,transifex:0064AB,transmission:D70008,transportforireland:00B274,transportforlondon:113B92,travisci:3EAAAF,traxsource:40A0FF,treehouse:5FCF80,trello:0052CC,trendmicro:D71921,tresorit:00A9E2,treyarch:000000,trezor:141609,tricentis:12438C,trilium:000000,triller:FF0089,trillertv:E61414,trimble:0063A3,trino:DD00A1,tripadvisor:34E0A1,tripdotcom:287DFA,trivago:E32851,trivy:1904DA,trmnl:F8654B,trove:2D004B,trpc:2596BE,truenas:0095D5,trueup:4E71DA,trulia:0A0B09,trustedshops:FFDC0F,trustpilot:00B67A,tryhackme:212C42,tryitonline:303030,tsnode:3178C6,tubi:7408FF,tui:D40E14,tumblr:36465D,turbo:5CD8E5,turborepo:FF1E56,turbosquid:FF8135,turkishairlines:C70A0C,turso:4FF8D2,tuta:850122,tuxedocomputers:000000,tv4play:E0001C,tvtime:FFD400,twenty:000000,twinkly:FCC15E,twinmotion:000000,twitch:9146FF,ty:46EBE1,typeform:262627,typeorm:FE0803,typer:000000,typescript:3178C6,typo3:FF8700,typst:239DAD,uber:000000,ubereats:06C167,ubiquiti:0559C9,ubisoft:000000,ublockorigin:800000,ubuntu:E95420,ubuntumate:84A454,udacity:02B3E4,udemy:A435F0,udotsdotnews:005EA6,ufc:D20A0A,uikit:2396F3,uipath:FA4616,ukca:000000,ultralytics:111F68,ulule:18A5D6,umami:000000,umbraco:3544B1,umbrel:5351FB,uml:FABD14,unacademy:08BD80,underarmour:1D1D1D,underscoredotjs:0371B5,undertale:E71D29,unicode:5455FE,unilever:1F36C7,uniqlo:FF0000,uniqlo_ja:FF0000,unitedairlines:002244,unitednations:009EDB,unity:FFFFFF,unjs:ECDC5A,unlicense:808080,unocss:333333,unpkg:000000,unraid:F15A2C,unrealengine:0E1128,unsplash:000000,unstop:1C4980,untappd:FFC000,upcloud:7B00FF,uphold:49CC68,uplabs:3930D8,upptime:1ABC9C,ups:150400,upstash:00E9A3,uptimekuma:5CDD8B,upwork:6FDA44,uservoice:FF6720,usps:333366,utorrent:76B83F,uv:DE5FE9,v:5D87BF,v0:000000,v2ex:1F1F1F,v8:4B8BF5,vaadin:00B4F0,vagrant:1868F2,vala:7239B3,valorant:FA4454,valve:F74843,vanillaextract:F786AD,vapor:0D0D0D,vault:FFEC6E,vaultwarden:000000,vauxhall:EB001E,vbulletin:184D66,vectary:6100FF,vectorlogozone:184D66,vectorworks:000000,veeam:00B336,veed:B6FF60,veepee:EC008C,vega:2450B2,vegas:1A1A1A,velocity:1BBAE0,velog:20C997,vencord:EB7396,venmo:008CFF,vercel:000000,verdaccio:4B5E40,veritas:B1181E,verizon:CD040B,vespa:85B09A,vestel:DD052B,vexxhost:2A1659,vfairs:EF4678,viadeo:F07355,viaplay:FE365F,viber:7360F2,viblo:5387C6,victoriametrics:621773,victronenergy:0066B2,vikunja:196AFF,vim:019733,vimeo:1AB7EA,vimeolivestream:0A0A20,vinted:007782,virgin:E10A0A,virginatlantic:DA0530,virginmedia:ED1A37,virtualbox:2F61B4,virustotal:394EFF,visa:1A1F71,visualparadigm:CC3333,visx:FF1231,vite:9135FF,vitepress:5C73E7,vitess:F16728,vitest:00FF74,vivaldi:EF3939,vivawallet:1F263A,vivino:A61A30,vivint:212721,vivo:415FFF,vk:0077FF,vlcmediaplayer:FF8800,vllm:30A2FF,vmware:607078,vodafone:E60000,voelkner:94C125,voidlinux:478061,voipdotms:E1382D,volkswagen:151F5D,volvo:003057,vonage:000000,vorondesign:ED3023,vowpalwabbit:FF81F9,vox:DA074A,vrchat:000000,vsco:000000,vscodium:2F80ED,vtex:ED125F,vuedotjs:4FC08D,vuetify:1867C0,vueuse:41B883,vulkan:A41E22,vultr:007BFC,vyond:D95E26,w3schools:04AA6D,wacom:000000,wagmi:000000,wagtail:43B1B0,wails:DF0000,wakatime:000000,walkman:000000,wallabag:3F6184,walletconnect:3B99FC,wantedly:21BDDB,wappalyzer:4608AD,warp:01A4FF,wasabi:01CD3E,wasmcloud:00BC8E,wasmer:4946DD,watchtower:416271,wattpad:FF500A,wayland:FFBC00,waze:33CCFF,wazirx:3067F0,wearos:4285F4,weasyl:990000,web3dotjs:F16822,webassembly:654FF0,webauthn:3423A6,webawesome:F36944,webcomponentsdotorg:29ABE2,webdotde:FFD800,webdriverio:EA5906,webex:000000,webflow:146EF5,webgl:990000,webgpu:005A9C,weblate:2ECCAA,webmin:7DA0D0,webmoney:036CB5,webpack:8DD6F9,webrtc:333333,webstorm:000000,webtoon:00D564,webtrees:2694E8,wechat:07C160,wegame:FAAB00,weightsandbiases:FFBE00,welcometothejungle:FFCD00,wellfound:000000,wellsfargo:D71E28,wemo:72D44C,weread:37A7FF,westernunion:FFDD00,wetransfer:409FFF,wezterm:4E49EE,wgpu:40E0D0,what3words:E11F26,whatsapp:25D366,wheniwork:51A33D,wikibooks:006699,wikidata:006699,wikidotgg:FF1985,wikidotjs:1976D2,wikimediacommons:006699,wikimediafoundation:000000,wikipedia:000000,wikiquote:006699,wikisource:006699,wikiversity:00649A,wikivoyage:006699,winamp:F93821,windsurf:0B100F,wine:800000,wipro:341C53,wire:000000,wireguard:88171A,wireshark:1679A7,wise:9FE870,wish:32E476,wistia:58B7FE,wix:0C6EFC,wizzair:C6007E,wolfram:DD1100,wolframlanguage:DD1100,wolframmathematica:DD1100,wondershare:000000,wondersharefilmora:07273D,woo:873EFF,woocommerce:96588A,wordpress:21759B,workplace:4526CE,worldhealthorganization:0093D5,wpengine:0ECAD4,wpexplorer:2563EB,wprocket:F56640,writedotas:5AC4EE,wwe:000000,wwise:00549F,wxt:67D55E,wykop:367DA9,wyze:1DF0BB,x:000000,xampp:FB7A24,xcode:147EFB,xdadevelopers:EA7100,xdotorg:F28834,xendit:4573FF,xero:13B5EA,xfce:2284F2,xiaohongshu:FF2442,xiaomi:FF6900,xing:006567,xml:005FAD,xmpp:002B5C,xo:5ED9C7,xrp:25A768,xsplit:0095DE,xstate:2C3E50,xubuntu:0044AA,xyflow:1A192B,yaak:814EDF,yabai:00364B,yale:FFD900,yamahacorporation:4B1E78,yamahamotorcorporation:E60012,yaml:CB171E,yandexcloud:5282FF,yarn:2C8EBB,ycombinator:F0652F,yelp:FF1A1A,yeti:00263C,yew:009A5B,yii:40B3D8,yoast:A61E69,yolo:111F68,youhodler:546DF9,youtube:FF0000,youtubegaming:FF0000,youtubekids:FF0000,youtubemusic:FF0000,youtubeshorts:FF0000,youtubestudio:FF0000,youtubetv:FF0000,yr:00B9F1,yubico:84BD00,yunohost:000000,zabka:006420,zaim:50A135,zalando:FF6900,zalo:0068FF,zap:00549E,zapier:FF4F00,zara:000000,zazzle:212121,zcash:F3B724,zcool:FFF200,zdf:FA7D19,zdotai:2D2D2D,zebpay:2072EF,zebratechnologies:000000,zectrix:000000,zedindustries:084CCF,zelle:6D1ED4,zenbrowser:F76F53,zend:0679EA,zendesk:03363D,zenn:3EA8FF,zenodo:1682D4,zensar:000000,zensical:FFA656,zerodha:387ED1,zerotier:FFB441,zettlr:1CB27E,zhihu:0084FF,zig:F7A41D,zigbee:EB0443,zigbee2mqtt:FFC135,ziggo:F48C00,zilch:00D287,zilliz:2858FF,zillow:006AFF,zincsearch:5BA37F,zingat:009CFB,zod:408AFF,zoho:E42527,zoiper:F47920,zola:EAE7D6,zomato:E23744,zoom:0B5CFF,zorin:15A6F0,zotero:CC2936,zsh:F15A24,zulip:6492FE,zx:F11A7B,zyte:B02CCE';
const SIMPLE_ICON_DOMAINS_RAW = '11ty.dev:eleventy,163.com:neteasecloudmusic,3ds.com:dassaultsystemes,42network.org:42,8card.net:eight,aa.com:americanairlines,about.google:googleforms,about.me:aboutdotme,abuse.ch:abusedotch,actransit.org:sanfranciscomunicipalrailway,ada-lang-io.github.io:ada,addy.io:addydotio,ads.google.com:googleads,ah.nl:albertheijn,airbnb.io:visx,airchina.com.cn:airchina,aldi-sued.de:aldisud,alfredapp.com:alfred,algolia.frontify.com:algolia,alibabagroup.com:alibabacloud,alistgo.com:alist,alpinejs.dev:alpinedotjs,ameblo.jp:ameba,ana.co.jp:ana,analog.com:ltspice,analytics.google.com:googleanalytics,android.com:androidstudio,ant.design:antdesign,apache.org:apacheairflow,apachefriends.org:xampp,app.follow.is:folo,app.revolt.chat:revoltdotchat,appgallery.huawei.com:appgallery,apple.com:airplayaudio,aquasec.com:aqua,area.autodesk.com:autodeskmaya,argos.co.uk:argos,ark.io:arkecosystem,arrow.apache.org:apachearrow,arvr.google.com:googlecardboard,assistant.google.com:googleassistant,astral.sh:ruff,atarivcs.com:atari,atlassian.com:confluence,atlassian.design:bamboo,att.com:atandt,audiokinetic.com:wwise,autentique.com.br:autentique,autodesk.com:autocad,autoitscript.com:autoit,automattic.com:gravatar,avatars.githubusercontent.com:resurrectionremixos,awaitwidget.com:await,b3log.org:siyuan,backstage.com:backstage_casting,bahn.de:deutschebahn,base-ui.com:baseui,battle.net:battledotnet,bcb.gov.br:pix,behance.net:behance,bentley.com:microstation,bigcommerce.co.uk:bigcommerce,bio.link:biolink,bk.com:burgerking,black.readthedocs.io:black,blackmagicdesign.com:davinciresolve,blockchain.com:blockchaindotcom,blockexplorer.minepi.com:pinetwork,blueprintjs.com:blueprint,bmc.com:bmcsoftware,boat-lifestyle.com:boat,boehringer-ingelheim.com:boehringeringelheim,bohemia.net:bohemiainteractive,bookingholdings.com:bookingdotcom,bookstackapp.com:bookstack,boostmobile.com:boost,boots-uk.com:boots,botble.com:botblecms,boxy-svg.com:boxysvg,br-automation.com:bandrautomation,braintreepayments.com:braintree,brand-box.marketing.just-eat.com:justeat,brandfetch.com:qlty,brandlogos.net:ducati,brandpad.io:astral,brave.com:basicattentiontoken,bricksbuilder.io:bricks,brm.io:matterdotjs,bsky.social:bluesky,bun.sh:bun,bunny.net:bunnydotnet,cachethq.io:cachet,caddyserver.com:caddy,cal.com:caldotcom,calendar.google.com:googlecalendar,careers.trip.com:tripdotcom,cash.app:cashapp,ccsd.cnrs.fr:hal,cdn-www.avid.com:protools,cdprojekt.com:gogdotcom,chain.link:chainlink,charlesproxy.com:charles,chartjs.org:chartdotjs,chat.mistral.ai:mistralai,chedraui.com.mx:chedraui,chess.com:chessdotcom,chia.net:chianetwork,chromewebstore.google.com:chromewebstore,chronicle.security:googlechronicle,chupachups.co.uk:chupachups,cirrus-ci.org:cirrusci,classroom.google.com:googleclassroom,clever-cloud.com:clevercloud,cloud.google.com:googlecloud,cloud.yandex.com:yandexcloud,cloudflare.com:cloudflareworkers,cloudskillsboost.google:qwiklabs,cnb.cool:cloudnativebuild,cncf-branding.netlify.app:containerd,co-operative.coop:coop,code.claude.com:claudecode,code.videolan.org:vlcmediaplayer,codeberg.org:forgejo,colab.research.google.com:googlecolab,commons.wiki.gg:wikidotgg,community.kde.org:kdeneon,concourse-ci.org:concourse,console.cloud.google.com:googlecloud,construct.net:construct3,containrrr.dev:watchtower,contributor-covenant.org:contributorcovenant,copaair.com:copaairlines,cordova.apache.org:apachecordova,corona-renderer.com:coronarenderer,coronalabs.com:coronaengine,counter-strike.net:counterstrike,countingworks.com:countingworkspro,cqc.com.cn:ccc,crates.io:rust,create.roblox.com:robloxstudio,creative.com:creativetechnology,crew-united.com:crewunited,critrole.com:criticalrole,crowdsource.google.com:crowdsource,cryptologos.cc:dogecoin,crystal-lang.org:crystal,csa-iot.org:zigbee,csair.com:chinasouthernairlines,csdn.net:csdn,cssinjs.org:jss,culturedcode.com:things,curl.haxx.se:curl,cycling74.com:max,d33wubrfki0l68.cloudfront.net:envoyproxy,daily.dev:dailydotdev,data.ai:datadotai,datadoghq.com:datadog,date-fns.org:datefns,db.com:deutschebank,debrid-link.com:debridlink,deezerbrand.com:deezer,dell.com:alienware,deno.com:deno,design.tui:tui,dev.to:devdotto,developer.mozilla.org:mdnwebdocs,dfinity.frontify.com:internetcomputer,dialogflow.cloud.google.com:dialogflow,dictionary.com:dictionarydotcom,digikey.com:digikeyelectronics,discovernetwork.com:discover,djangoproject.com:django,dmm-corp.com:dmm,dnd.wizards.com:dungeonsanddragons,docs.google.com:googledocs,docs.rs:rust,doctrine-project.org:doctrine,doist.com:todoist,dpdhl-brands.com:dhl,drive.google.com:googledrive,dw.com:deutschewelle,dwavesys.com:dwavesystems,dwm.suckless.org:dwm,e.leclerc:edotleclerc,ea.com:ea,earth.google.com:googleearth,eclipse.org:eclipseadoptium,elastic.co:beats,electron.build:electronbuilder,electronjs.org:electron,embarcadero.com:cplusplusbuilder,embark-studios.com:embark,emberjs.com:emberdotjs,epicgames.com:epicgames,es.wikipedia.org:metrodelaciudaddemexico,esotericsoftware.com:spine,esri.com:arcgis,etihad.com:etihadairways,europa.eu:europeanunion,europeanpaymentscouncil.eu:sepa,every.org:everydotorg,experts-exchange.com:expertsexchange,express.com:expressdotcom,f-droid.org:fdroid,facebook.github.io:metro,facebookbrand.com:facebooklive,falconframework.org:falcon,fandomdesignsystem.com:fandom,fb.com:facebook,fcaci.com:fiat,fecdn.luogu.com.cn:luogu,fedoraproject.org:epel,ferrari.com:ferrarinv,filamentphp.com:filament,file.io:filedotio,files.google.com:files,filmora.wondershare.com:wondersharefilmora,finecobank.com:fineco,firebase.google.com:firebase,firecore.com:infuse,firefly-iii.org:fireflyiii,firstinspires.org:first,fish.audio:fishaudio,fite.tv:trillertv,fly.io:flydotio,flypgs.com:pegasusairlines,fontawesome.com:webawesome,fontba.se:fontbase,fonts.google.com:googlefonts,fonts.gstatic.com:gmail,formula1.com:f1,forum.image.sc:imagedotsc,forums.alliedmods.net:alliedmodders,forums.ni.com:labview,forums.visual-paradigm.com:visualparadigm,fossil-scm.org:fossilscm,foundation.wikimedia.org:wikimediafoundation,foundry.com:katana,foursquare.com:swarm,foxtel.com.au:foxtel,fr.m.wikipedia.org:cnes,frame.work:framework,fraunhofer.de:fraunhofergesellschaft,freebsdfoundation.org:bsd,fritz.com:avm,frype.com:draugiemdotlv,fuga.cloud:fugacloud,fylehq.com:fyle,gamesci.cn:gamescience,gaming.youtube.com:youtubegaming,gatsbyjs.com:gatsby,ge.com:generalelectric,gemini.google.com:googlegemini,gerrit-review.googlesource.com:gerrit,getadblock.com:adblock,getaegis.app:aegisauthenticator,getbento.com:bentobox,getbootstrap.com:bootstrap,getcomposer.org:composer,getgrav.org:grav,gethearth.com:hearth,geticonjar.com:iconjar,getkirby.com:kirby,getmonero.org:monero,getoutline.com:outline,getpelican.com:pelican,getpostman.com:postman,getsession.org:session,getsharex.com:sharex,getsol.us:solus,getuikit.com:uikit,git-lfs.github.com:gitlfs,git-scm.com:git,git-tower.com:tower,git.gnupg.org:gnuprivacyguard,git.savannah.gnu.org:gnuemacs,gitee.com:gitee,gitignore.io:gitignoredotio,gitlab.freedesktop.org:wayland,gitlab.gnome.org:gimp,gitlab.winehq.org:wine,gl-inet.com:gldotinet,global.abb:abb,global.jcb:jcb,glovoapp.com:glovo,gm.com:generalmotors,gnu.org:gnusocial,gohugo.io:hugo,goindigo.in:indigo,golang.org:go,google.com:googleadsense,google.github.io:zx,gotinder.com:tinder,gov.uk:ukca,graphisoft.com:archicad,graphite.art:graphite_editor,gs.com:goldmansachs,gskbrandhub.com:gsk,gsmarena.com:gsmarenadotcom,gstreamer.freedesktop.org:gstreamer,guitar-pro.com:guitarpro,gym.openai.com:openaigym,hacs.xyz:homeassistantcommunitystore,handshake.org:handshake_protocol,hashicorp.com:consul,hatenacorp.jp:hatenabookmark,hdfcsales.com:hdfcbank,hearthis.at:hearthisdotat,helix-editor.com:helix,hellofreshgroup.com:hellofresh,help-note.com:note,hevyapp.com:hevy,hg.openjdk.java.net:openjdk,hihonor.com:honor,hilton.com:hiltonhotelsandresorts,hive.io:hive_blockchain,hivehome.com:hive,home.barclays:barclays,home.google.com:googlehome,home.kred:kred,hootsuite.widencollective.com:hootsuite,hotels.com:hotelsdotcom,hotwired.dev:hotwire,huawei.com:huawei,hub.docker.com:docker,hungryjacks.com.au:hungryjacks,hy.tencent.ai:tencenthy,hydrogenaud.io:foobar2000,hydron.holdings:g2g,iceland.co.uk:iceland,icloud.com:icloud,icons8.com:lunacy,ifood.com.br:ifood,ig.com:instagram,iheart.com:iheartradio,iledefrance-mobilites.fr:iledefrancemobilites,imgurinc.com:imgur,imoulife.com:imou,inertiajs.com:inertia,influxdata.github.io:influxdb,insideok.ru:odnoklassniki,inspirehep.net:inspire,instructure.com:canvas,interaction-design.org:interactiondesignfoundation,intuit.com:quickbooks,ionic.io:stencil,ionicframework.com:ionic,iris.co.uk:iris,irishtimes.com:theirishtimes,isro.gov.in:isro,itch.io:itchdotio,iterative.ai:dvc,itunes.apple.com:strava,itvmedia.co.uk:itvx,jal.co.jp:japanairlines,jamesonwhiskey.com:jameson,jboss.org:quarkus,jestjs.io:jest,jetbrains.com:clion,jfrog.com:jfrogpipelines,jinja.palletsprojects.com:jinja,join-lemmy.org:lemmy,joinfirefish.org:firefish,joinhandshake.com:handshake,joinhoney.com:honey,joinpeertube.org:peertube,jrhokkaido.co.jp:jrgroup,js.wiki:wikidotjs,jules.google:googlejules,juniper.net:junipernetworks,jwt.io:jsonwebtokens,kaiostech.com:kaios,kakaocorp.com:kakao,kali.org:kalilinux,kde.org:kdeplasma,keil.arm.com:armkeil,keystonejs.com:keystone,khanacademy.zendesk.com:khanacademy,khronos.org:gltf,kingston.com:kingstontechnology,kitware.com:cmake,koajs.com:koa,kobo.com:rakutenkobo,koc.com.tr:koc,konghq.com:kong,krafton.com:pubg,kubernetes.io:kubernetes,labcenter.com:proteus,langchain.com:langchaincorporate,laravel-livewire.com:livewire,leetcode.cn:leetcode,leica-camera.com:leica,lenovo.com:lenovo,levels.fyi:levelsdotfyi,libera.chat:liberadotchat,lightburnsoftware.com:lightburn,linktr.ee:linktree,linuxfoundation.org:linux,lionairthai.com:lionair,litecoin-foundation.org:litecoin,livestream.com:vimeolivestream,localwp.com:local,loop.frontiersin.org:loop,lot.com:lotpolishairlines,lottiefiles.github.io:lottiefiles,lpi.org:linuxprofessionalinstitute,lumen.laravel.com:lumen,lydia-app.com:lydia,m3.material.io:materialdesign,macysinc.com:macys,magasins-u.com:magasinsu,magicalmirai.com:piapro,mail.com:maildotcom,mail.proton.me:protonmail,makeuseof.com:muo,maps.google.com:googlemaps,mariadb.org:mariadbfoundation,marketingplatform.google.com:googleanalytics,maxon.net:cinema4d,maytagcommerciallaundry.com:maytag,mazedesign.notion.site:maze,meet.google.com:googlemeet,meituan.com:dazhongdianping,mercedes-amg.com:amg,mercurial-scm.org:mercurial,messages.google.com:googlemessages,meta.ai:metaai,meta.com:facebook,metabrainz.org:musicbrainz,metal.equinix.com:equinixmetal,mg.co.uk:mg,mi.com:xiaomi,micro.blog:microdotblog,min.io:minio,mingw-w64.org:mingww64,misskey-hub.net:misskey,mlh.io:majorleaguehacking,mochajs.org:mocha,models-resource.com:themodelsresource,mongoose.ws:mongoosedotws,monkey-tie.com:monkeytie,moonshot.cn:moonshotai,moonshotai.github.io:kimi,more.ko-fi.com:kofi,mosmetro.ru:moscowmetro,motorola-global-portal-de.custhelp.com:motorola,movistar.com.co:movistar,mozilla.design:firefox,mpg.de:maxplanckgesellschaft,msi.com:msibusiness,mttr.net:matternet,mueller.de:muller,music.163.com:neteasecloudmusic,music.apple.com:applemusic,music.youtube.com:youtubemusic,my.mail.ru:maildotru,mygreatlearning.com:greatlearning,myhermes.de:hermes,myvmware.workspaceair.com:vmware,namu.wiki:namuwiki,nationalrailguidelines.co.uk:nationalrail,nbcnews.com:nbc,netto-online.de:netto,news.ycombinator.com:ycombinator,nextbillion.ai:nextbilliondotai,nextjs.org:nextdotjs,nfc-forum.org:nfc,nicovideo.jp:niconico,nike.com:jordan,nim-lang.org:nim,nodejs.org:nodedotjs,nordicsemi.com:nordicsemiconductor,noti.st:notist,nova.laravel.com:laravelnova,nowtv.com:now,npmjs.com:npm,ns.nl:nederlandsespoorwegen,nubank.com.br:nubank,nucleoapp.com:nucleo,nuxt.com:nuxt,nytimes.com:newyorktimes,observablehq.com:observable,octopus.com:octopusdeploy,omada.tplinkcloud.com:omadacloud,one.one.one.one:1dot1dot1dot1,onepeloton.com:peloton,open-vsx.org:openvsx,openapis.org:openapiinitiative,opencagedata.com:opencage,openshift.com:redhatopenshift,opensource.org:opensourceinitiative,opera.com:operagx,orcid.figshare.com:orcid,orgmode.org:org,osgeo.org:gdal,oshkoshdefense.com:oshkosh,oshwa.org:opensourcehardware,osu.ppy.sh:osu,ottogroup.com:otto,oxygenbuilder.com:oxygen,oyorooms.com:oyo,p5js.org:p5dotjs,packtpub.com:packt,paddlepaddle.org.cn:paddlepaddle,pages.cloudflare.com:cloudflarepages,pages.github.com:githubpages,pagseguro.uol.com.br:pagseguro,paloalto.com:paloaltosoftware,pandas.pydata.org:pandas,pandoraforbrands.com:pandora,paramount.com:paramountplus,parse.ly:parsedotly,partner.steamgames.com:steam,partnermarketinghub.withgoogle.com:android,passportjs.org:passport,pay.google.com:googlepay,pay.samsung.com:samsungpay,peugeot.co.uk:peugeot,philips-hue.com:philipshue,photonengine.com:photon,photos.google.com:googlephotos,pi-hole.net:pihole,piaggiogroup.com:vespa,picard.fr:picardsurgeles,picarto.tv:picartodottv,pingcap.com:tidb,piolabs.com:platformio,pkg.go.dev:go,planetary.org:theplanetarysociety,platform.sh:platformdotsh,play.google.com:googleplay,player.fm:playerfm,player.me:playerdotme,playstation.com:playstation,pm2.keymetrics.io:pm2,pnpm.io:pnpm,pola.rs:polars,portswigger.net:burpsuite,powerswhiskey.com:powers,pptr.dev:puppeteer,pr.co:prdotco,preactjs.com:preact,presse.notebooksbilliger.de:nbb,presse.oebb.at:obb,primefaces.org:primeng,primer.style:githubcopilot,projects.invisionapp.com:pantheon,projects.linuxmint.com:cinnamon,pronouns.page:pronounsdotpage,prosiebensat1.com:sat1,proto.io:protodotio,protocols.io:protocolsdotio,proton.me:proton,pubmed.ncbi.nlm.nih.gov:pubmed,puri.sm:purism,python-poetry.org:poetry,python-visualization.github.io:folium,python.org:python,pytorch.org:pytorch,qzone.qq.com:qzone,r-project.org:r,racket-lang.org:racket,radiant.earth:radiantearth,radix-ui.com:radixui,rapidapi.com:rapid,ratp.fr:metrodeparis,rcd.gg:premid,react.dev:react,react.semantic-ui.com:semanticuireact,reactjs.org:react,read.cv:readdotcv,read.douban.com:doubanread,readdc.com:dcentertainment,recoiljs.org:recoil,red-lang.org:red,redditinc.com:reddit,redragonshop.com:redragon,reka-ui.com:rekaui,remedygames.com:remedyentertainment,remove.bg:removedotbg,renaultgroup.com:renault,render.otoy.com:octanerender,repl.it:replit,rescript-lang.org:rescript,revealjs.com:revealdotjs,ril.com:relianceindustrieslimited,rimac-automobili.com:rimacautomobili,roadmap.sh:roadmapdotsh,rocket.chat:rocketdotchat,rog.asus.com:republicofgamers,rolls-roycemotorcars.com:rollsroyce,rollupjs.org:rollupdotjs,roonlabs.com:roon,root-me.org:rootme,roots.io:rootsbedrock,rotary.org:rotaryinternational,rstudio.com:rstudioide,rtl2.de:rtlzwei,ruby-lang.org:ruby,runrun.it:runrundotit,rust-lang.org:rust,s7.ru:s7airlines,sailsjs.com:sailsdotjs,sass-lang.com:sass,satoshilabs.visualbook.pro:trezor,saudiatechnic.com:saudia,scala-lang.org:scala,scan.co.uk:scan,scp-wiki.wikidot.com:scpfoundation,scrollrevealjs.org:scrollreveal,scrutinizer-ci.com:scrutinizerci,se.com:schneiderelectric,search.google.com:googlesearchconsole,seeklogo.com:renren,semantic-ui.com:semanticui,sfml-dev.org:sfml,sheets.google.com:googlesheets,sidefx.com:houdini,sidequestvr.com:sidequest,simpleicons.org:simpleiconscdn,singaporeair.com:singaporeairlines,single-market-economy.ec.europa.eu:ce,sites.google.com:sumologic,skoda-connect.com:skoda,skysports.com:sky,slides.google.com:googleslides,smugmughelp.com:smugmug,socket.io:socketdotio,soliditylang.org:solidity,solidjs.com:solid,solved.ac:solveddotac,sonarsource.com:sonar,sounds-resource.com:thesoundsresource,southwest.com:southwestairlines,sparkar.facebook.com:sparkar,spiegel.de:derspiegel,spri.ng:spring_creators,spring.io:springboot,spriters-resource.com:thespritersresource,square-enix.com:squareenix,squareup.com:square,st.com:stmicroelectronics,stackoverflow.com:serverfault,stackoverflow.design:superuser,stadia.google.com:stadia,start.gg:startdotgg,steampowered.com:steam,stellantis.com:chrysler,stimulus.hotwire.dev:stimulus,store.steampowered.com:steam,stryker-mutator.io:stryker,studio.youtube.com:youtubestudio,styled-components.com:styledcomponents,styleguide.torproject.org:torbrowser,stylesha.re:styleshare,substrate.dev:paritysubstrate,subversion.apache.org:subversion,suite.st:suitest,summerofcode.withgoogle.com:googlesummerofcode,supertop.co:castro,svelte.dev:svelte,sw.kovidgoyal.net:kitty,swiperjs.com:swiper,swr.vercel.app:swr,t.me:telegram,tagmanager.google.com:googletagmanager,taichi-lang.org:taichilang,taichi.graphics:taichigraphics,tails.boum.org:tails,tailwindcss.com:tailwindcss,take2games.com:taketwointeractivesoftware,tatasteel.com:tata,tealhq.com:teal,teamtreehouse.com:treehouse,telefonica.de:o2,telegra.ph:telegraph,tensorflow.org:tensorflow,testing-library.com:testinglibrary,tfl.gov.uk:transportforlondon,theactigraph.com:actigraph,thegameawards.com:tga,themoviedb.org:themoviedatabase,thenounproject.com:nounproject,thepartnermarketinghub.withgoogle.com:androidauto,theregister.co.uk:theregister,thetileapp.com:tile,tilda.cc:tildapublishing,tio.run:tryitonline,tkb.ch:thurgauerkantonalbank,tmap.t-mobile.com:deutschetelekom,toggl.com:toggltrack,tollgroup.com:toll,top.gg:topdotgg,toradex.com:torizon,tourboxtech.com:tourbox,tp-link.com:kasasmart,traefik.io:traefikproxy,traffic.cv:trafficdotcv,travis-ci.com:travisci,tripadvisor.mediaroom.com:tripadvisor,trove.nla.gov.au:trove,turbo.hotwired.dev:turbo,tv.apple.com:appletv,twitch.tv:twitch,typer.tiangolo.com:typer,typescriptlang.org:typescript,typestrong.org:tsnode,uber.com:ubereats,ubuntu-mate.org:ubuntumate,ubuntu.com:canonical,ui.com:ubiquiti,ui.shadcn.com:shadcnui,uk.ceair.com:chinaeasternairlines,ultralytics.com:yolo,ulule.frontify.com:ulule,un.org:unitednations,uniqlo.com:uniqlo_ja,united-internet.de:1and1,united.com:unitedairlines,upptime.js.org:upptime,uptime.kuma.pet:uptimekuma,usebruno.com:bruno,usefathom.com:fathom,user-images.githubusercontent.com:lerna,usnews.com:udotsdotnews,v2.lucia-auth.com:lucia,valvesoftware.com:sourceengine,vectorlogo.zone:vectorlogozone,vegascreativesoftware.com:vegas,vercel.com:aisdk,verizondigitalmedia.com:verizon,viadeo.journaldunet.com:viadeo,vimeo.com:vimeo,vive.com:htcvive,voip.ms:voipdotms,volvocars.com:volvo,vtlogo.com:chemex,vuejs.org:vuedotjs,vuetifyjs.com:vuetify,vw.com:volkswagen,w3.org:html5,wa.me:whatsapp,wandb.ai:weightsandbiases,wantedlyinc.com:wantedly,washingtonpost.com:thewashingtonpost,weather.com:theweatherchannel,web.de:webdotde,web.hypothes.is:hypothesis,web.vodafone.com.eg:vodafone,web.whatsapp.com:whatsapp,webcomponents.org:webcomponentsdotorg,webdriver.io:webdriverio,webpack.js.org:webpack,webtoons.com:webtoon,wegame.com.cn:wegame,weread.qq.com:weread,who.int:worldhealthorganization,wiki.diasporafoundation.org:diaspora,wiki.documentfoundation.org:libreoffice,wiki.nobaraproject.org:nobaralinux,wirelesspowerconsortium.com:qi,wolfram.com:wolframlanguage,woocommerce.com:woo,wp-rocket.me:wprocket,wpastra.com:astra,write.as:writedotas,www2.hm.com:handm,xda-developers.com:xdadevelopers,xperi.com:dts,xrpl.org:xrp,y.music.163.com:neteasecloudmusic,yalehome.com:yale,yalter.github.io:niri,yamaha.com:yamahacorporation,yarnpkg.com:yarn,yiiframework.com:yii,youtu.be:youtube,z-cdn.chatglm.cn:zdotai,z.cash:zcash,zalando.co.uk:zalando,zaproxy.org:zap,zcool.com.cn:zcool,zebra.com:zebratechnologies,zellepay.com:zelle,ziggosport.nl:ziggo,zoom.us:zoom';

let simpleIconSlugMap: Map<string, string>|null = null;
let simpleIconDomainMap: Map<string, string>|null = null;

function ensureSimpleIconMaps() {
  if (simpleIconSlugMap && simpleIconDomainMap) {
    return;
  }
  simpleIconSlugMap = new Map();
  for (const pair of SIMPLE_ICON_SLUGS_RAW.split(',')) {
    const idx = pair.indexOf(':');
    if (idx > 0) {
      simpleIconSlugMap.set(pair.slice(0, idx), pair.slice(idx + 1));
    }
  }
  simpleIconDomainMap = new Map();
  for (const pair of SIMPLE_ICON_DOMAINS_RAW.split(',')) {
    const idx = pair.indexOf(':');
    if (idx > 0) {
      simpleIconDomainMap.set(pair.slice(0, idx), pair.slice(idx + 1));
    }
  }
}

function contrastFgForHex(hex6: string): string {
  const r = parseInt(hex6.slice(0, 2), 16);
  const g = parseInt(hex6.slice(2, 4), 16);
  const b = parseInt(hex6.slice(4, 6), 16);
  const lum = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255;
  return lum > 0.72 ? '18181b' : 'ffffff';
}

export function resolveSimpleIcon(rawUrl: string): SimpleIconMatch|null {
  const host = extractSiteHostname(rawUrl);
  if (!host) {
    return null;
  }
  ensureSimpleIconMaps();
  const slugMap = simpleIconSlugMap!;
  const domainMap = simpleIconDomainMap!;

  let slug = domainMap.get(host) || '';
  const parts = host.split('.');
  if (!slug && parts.length >= 2) {
    const rootDomain = parts.slice(-2).join('.');
    slug = domainMap.get(rootDomain) || '';
  }
  if (!slug && parts.length >= 3) {
    const root3 = parts.slice(-3).join('.');
    slug = domainMap.get(root3) || '';
  }
  if (!slug && parts.length >= 2) {
    // Try primary domain label (e.g. airbnb.com -> airbnb, nextjs.org -> nextjs)
    const label = parts[parts.length - 2]!.replace(/[^a-z0-9]/g, '');
    if (label && slugMap.has(label)) {
      slug = label;
    } else if (parts.length >= 3) {
      const sub = parts[0]!.replace(/[^a-z0-9]/g, '');
      const combined = `${sub}${label}`;
      if (slugMap.has(combined)) {
        slug = combined;
      } else if (sub && sub !== 'www' && sub !== 'app' && sub !== 'console' &&
          sub !== 'dashboard' && sub !== 'docs' && sub !== 'api' &&
          slugMap.has(sub)) {
        slug = sub;
      }
    }
  }
  if (!slug) {
    return null;
  }
  const hex = slugMap.get(slug);
  if (!hex) {
    return null;
  }
  const fgHex = contrastFgForHex(hex);
  return {
    slug,
    bg: `#${hex}`,
    fg: `#${fgHex}`,
    svgUrl: `/bo-icon/simple/${slug}/${fgHex}.svg`,
  };
}


export interface LobeIconMatch {
  slug: string;
  isColor: boolean;
  svgUrl: string;
}

const LOBE_ICON_COLOR_RAW = 'adobe,adobefirefly,agentvoice,ai2,ai302,ai360,aihubmix,aimass,aionlabs,airjelly,akashchat,alibaba,alibabacloud,amdradeoncloud,amp,anspire,antgroup,antigravity,anyscale,apertis,appwrite,arcee,askverdict,assemblyai,automatic,aws,aya,azure,azureai,baichuan,baidu,baiducloud,bailian,bedrock,bilibili,bing,bocha,brave,briaai,burncloud,bytedance,celestoai,centml,cerebras,chatglm,cherrystudio,civitai,claude,claudecode,cloudflare,codebuddy,codeflicker,codegeex,codex,cogvideo,cogview,cohere,colab,cometapi,comfyui,commanda,copilot,copilotkit,coqui,crewai,crusoe,dalle,dbrx,decart,deepcogito,deepinfra,deepl,deepmind,deepseek,devin,dify,doc2x,docsearch,dothoosh,doubao,empiriolabs,essentialai,exa,fal,fastgpt,featherless,figma,firecrawl,fireworks,gemini,geminicli,gemma,glmv,google,googlecloud,gradio,greenpt,greptile,hailuo,higress,huawei,huaweicloud,huggingface,hunyuan,hyperbolic,iflytekcloud,inceptron,infermatic,infinigence,internlm,jimeng,junie,kimi,kiro,kling,kluster,kolors,kwaipilot,langchain,langfuse,langgraph,langsmith,leptonai,lg,ling,livekit,llamaindex,llava,llmapi,lobebase,lobehub,longcat,lovable,luma,make,mcpso,menlo,meshy,meta,metaai,microsoft,minimax,mistral,modelscope,monica,morph,moxt,muse,myshell,n8n,nanobanana,newapi,nextbit,nova,novita,nplcloud,nvidia,obsidian,openchat,openclaw,openhands,openrouter,palm,perplexity,phala,phidata,pixverse,player2,poe,poolside,ppio,prunaai,pydanticai,qingyan,qiniu,qoder,qwen,reflection,replit,rsshub,rwkv,sakana,sambanova,search1api,searxng,sensenova,siliconcloud,sillytavern,skywork,smithery,snowflake,sophnet,sora,spark,speedai,stability,statecloud,stepfun,straico,streamlake,sub2api,submodel,tabbit,targon,tavily,tencent,tencentcloud,tiangong,tii,together,trae,tripo,udio,unionalpha,unsloth,unstructured,upstage,venice,vertexai,vidu,vllm,volcengine,voyage,wandb,wenxin,workbuddy,workersai,xinference,xpay,xuanyuan,yi,yuanbao,zapier,zeabur,zencoder,zeroone,zhipu';
const LOBE_ICON_MONO_RAW = 'ace,adobe,adobefirefly,agentvoice,agnesai,agui,ai2,ai21,ai302,ai360,aihubmix,aimass,aimlapi,aionlabs,airjelly,aistudio,akashchat,alephalpha,alibaba,alibabacloud,amdradeoncloud,amp,anspire,antgroup,anthropic,antigravity,anyscale,apertis,apple,appwrite,arcee,askverdict,assemblyai,atlascloud,automatic,aws,aya,azure,azureai,baai,baichuan,baidu,baiducloud,bailian,baseten,bedrock,bfl,bilibili,bilibiliindex,bing,bocha,brave,briaai,browserless,burncloud,bytedance,capcut,celestoai,centml,cerebras,chatglm,cheaperinference,cherrystudio,chutes,civitai,claude,claudecode,cline,clipdrop,cloudflare,codebuddy,codeflicker,codegeex,codex,cogvideo,cogview,cohere,colab,cometapi,comfyui,commanda,commandcode,copilot,copilotkit,coqui,coze,crewai,crusoe,cursor,cybercut,dalle,dbrx,decart,deepai,deepcogito,deepinfra,deepl,deepmind,deepseek,devin,dify,digitalocean,doc2x,docsearch,dolphin,dothoosh,dotsstudio,doubao,dreammachine,elevenlabs,elevenx,empiriolabs,essentialai,exa,fal,fastgpt,featherless,figma,firecrawl,fireworks,fishaudio,flexai,flora,flowith,flux,friendli,gemini,geminicli,gemma,giteeai,github,githubcopilot,glama,glif,glmv,gmicloud,google,googlecloud,goose,gradio,greenpt,greptile,grok,grokbot,groq,hailuo,haiper,happyhorse,hedra,hermesagent,higress,huawei,huaweicloud,huggingface,hunyuan,hyperbolic,ibm,ideogram,iflytekcloud,inception,inceptron,inference,infermatic,infinigence,inflection,internlm,ionet,jimeng,jina,junie,kagi,kilocode,kimi,kiro,kling,kluster,kolors,krea,kwaikat,kwaipilot,lambda,langchain,langfuse,langgraph,langsmith,leptonai,lg,lightricks,ling,liquid,livekit,llamaindex,llava,llmapi,llmgateway,lmstudio,lobebase,lobehub,lobot,longcat,lovable,lovart,luma,magic,magpie,make,manus,mastra,mcp,mcpso,menlo,meshy,meta,metaai,metagpt,microsoft,midjourney,minimax,mistral,modelscope,monica,moonshot,morph,moxt,muse,myshell,n8n,nanobanana,nebius,newapi,nextbit,notebooklm,notion,nousresearch,nova,novelai,novita,nplcloud,nvidia,obsidian,ollama,omlx,openai,openchat,openclaw,opencode,openhands,openhuman,openrouter,openwebui,palm,parasail,perceptron,perplexity,phala,phidata,phind,pi,pika,pixverse,player2,poe,pollinations,poolside,ppio,prunaai,pydanticai,qingyan,qiniu,qoder,qwen,railway,recraft,reflection,reka,relace,replicate,replit,reve,roocode,rsshub,runway,rwkv,sakana,sambanova,search1api,searchapi,searxng,sensenova,siliconcloud,sillytavern,skywork,slock,smithery,snowflake,sophnet,sora,spark,speedai,stability,statecloud,stepfun,straico,streamlake,sub2api,submodel,suno,sync,tabbit,targon,tavily,tencent,tencentcloud,tiangong,tii,together,topazlabs,trae,tripo,turix,typesafeai,udio,unionalpha,unsloth,unstructured,upstage,v0,vectorizerai,venice,vercel,vertexai,vidu,viggle,vllm,volcengine,voyage,wafer,wandb,wavespeed,wenxin,windsurf,workbuddy,workersai,worldrouter,xai,xiaomimimo,xinference,xpay,xuanyuan,yandex,yi,youmind,yuanbao,zai,zapier,zeabur,zencoder,zenmux,zeroone,zhipu';
const LOBE_ICON_DOMAINS_RAW = 'chatgpt.com:openai,openai.com:openai,claude.ai:claude,anthropic.com:anthropic,chat.deepseek.com:deepseek,deepseek.com:deepseek,grok.com:grok,x.ai:grok,doubao.com:doubao,qianwen.com:qwen,tongyi.aliyun.com:qwen,qwen.ai:qwen,kimi.moonshot.cn:kimi,kimi.ai:kimi,moonshot.cn:kimi,gemini.google.com:gemini,aistudio.google.com:aistudio,notebooklm.google.com:notebooklm,volcengine.com:volcengine,console.volcengine.com:volcengine,cloud.tencent.com:tencentcloud,aliyun.com:alibabacloud,alibabacloud.com:alibabacloud,cloud.baidu.com:baiducloud,huaweicloud.com:huaweicloud,perplexity.ai:perplexity,github.com:github,vercel.com:vercel,cloudflare.com:cloudflare,dash.cloudflare.com:cloudflare,figma.com:figma,notion.so:notion,huggingface.co:huggingface,cursor.com:cursor,ollama.com:ollama,mistral.ai:mistral,cohere.com:cohere,groq.com:groq,together.ai:together,replicate.com:replicate,openrouter.ai:openrouter,poe.com:poe,v0.dev:v0,midjourney.com:midjourney,suno.com:suno,runwayml.com:runway,elevenlabs.io:elevenlabs,baidu.com:baidu,bytedance.com:bytedance,zhipuai.cn:zhipu,bigmodel.cn:zhipu,chatglm.cn:chatglm,minimax.io:minimax,hailuoai.com:hailuo,baichuan-ai.com:baichuan,sensetime.com:sensenova,stepfun.com:stepfun,01.ai:yi,coze.com:coze,coze.cn:coze,dify.ai:dify,n8n.io:n8n,langchain.com:langchain,railway.com:railway,railway.app:railway,google.com:google,google.com.hk:google,bing.com:bing,bilibili.com:bilibili,adobe.com:adobe,microsoft.com:microsoft,apple.com:apple,meta.ai:metaai,meta.com:meta,nvidia.com:nvidia,aws.amazon.com:aws,azure.microsoft.com:azure,cloud.google.com:googlecloud,deepl.com:deepl,obsidian.md:obsidian,replit.com:replit,lovable.dev:lovable,windsurf.com:windsurf,trae.ai:trae,siliconflow.cn:siliconcloud,siliconflow.com:siliconcloud,modelscope.cn:modelscope,yuanbao.tencent.com:yuanbao,hunyuan.tencent.com:hunyuan,jimeng.jianying.com:jimeng,klingai.com:kling,vidu.com:vidu,vidu.studio:vidu,capcut.com:capcut,zapier.com:zapier,make.com:make,zeabur.com:zeabur,appwrite.io:appwrite,digitalocean.com:digitalocean,brave.com:brave,kagi.com:kagi,firecrawl.dev:firecrawl,tavily.com:tavily,exa.ai:exa,wandb.ai:wandb,snowflake.com:snowflake,stability.ai:stability,civitai.com:civitai,ideogram.ai:ideogram,recraft.ai:recraft,krea.ai:krea,luma.ai:luma,lumalabs.ai:luma,pika.art:pika,udio.com:udio,hedra.com:hedra,fal.ai:fal,fireworks.ai:fireworks,cerebras.ai:cerebras,sambanova.ai:sambanova,deepinfra.com:deepinfra,novita.ai:novita,lepton.ai:leptonai,manus.im:manus,devin.ai:devin,monica.im:monica,flowith.io:flowith,gradio.app:gradio,lmstudio.ai:lmstudio,openwebui.com:openwebui,cherry-ai.com:cherrystudio,fastgpt.in:fastgpt,langfuse.com:langfuse,livekit.io:livekit,qiniu.com:qiniu,xinghuo.xfyun.cn:spark,yiyan.baidu.com:wenxin,tiangong.cn:tiangong,skywork.ai:skywork';

let lobeColorSet: Set<string>|null = null;
let lobeMonoSet: Set<string>|null = null;
let lobeDomainMap: Map<string, string>|null = null;

function ensureLobeIconMaps() {
  if (lobeColorSet && lobeMonoSet && lobeDomainMap) {
    return;
  }
  lobeColorSet = new Set(LOBE_ICON_COLOR_RAW.split(','));
  lobeMonoSet = new Set(LOBE_ICON_MONO_RAW.split(','));
  lobeDomainMap = new Map();
  for (const pair of LOBE_ICON_DOMAINS_RAW.split(',')) {
    const idx = pair.indexOf(':');
    if (idx > 0) {
      lobeDomainMap.set(pair.slice(0, idx), pair.slice(idx + 1));
    }
  }
}

export function resolveLobeIcon(rawUrl: string): LobeIconMatch|null {
  const host = extractSiteHostname(rawUrl);
  if (!host) {
    return null;
  }
  ensureLobeIconMaps();
  const colorSet = lobeColorSet!;
  const monoSet = lobeMonoSet!;
  const domainMap = lobeDomainMap!;
  const hasSlug = (s: string) => colorSet.has(s) || monoSet.has(s);

  let slug = domainMap.get(host) || '';
  const parts = host.split('.');
  if (!slug && parts.length >= 2) {
    slug = domainMap.get(parts.slice(-2).join('.')) || '';
  }
  if (!slug && parts.length >= 3) {
    slug = domainMap.get(parts.slice(-3).join('.')) || '';
  }
  if (!slug && parts.length >= 2) {
    const label = parts[parts.length - 2]!.replace(/[^a-z0-9]/g, '');
    if (label && hasSlug(label)) {
      slug = label;
    } else if (parts.length >= 3) {
      const sub = parts[0]!.replace(/[^a-z0-9]/g, '');
      const combined = `${sub}${label}`;
      if (hasSlug(combined)) {
        slug = combined;
      } else if (sub && sub !== 'www' && sub !== 'app' && sub !== 'console' &&
          sub !== 'dashboard' && sub !== 'docs' && sub !== 'api' &&
          hasSlug(sub)) {
        slug = sub;
      }
    }
  }
  if (!slug || !hasSlug(slug)) {
    return null;
  }
  const isColor = colorSet.has(slug);
  const fileName = isColor ? `${slug}-color.svg` : `${slug}.svg`;
  return {
    slug,
    isColor,
    svgUrl: `/bo-icon/lobe/${fileName}`,
  };
}

const SITE_FALLBACK_GRADIENTS: string[] = [
  'linear-gradient(135deg, #334155 0%, #0f172a 100%)',
  'linear-gradient(135deg, #4f46e5 0%, #312e81 100%)',
  'linear-gradient(135deg, #0d9488 0%, #115e59 100%)',
  'linear-gradient(135deg, #2563eb 0%, #1e40af 100%)',
  'linear-gradient(135deg, #7c3aed 0%, #4c1d95 100%)',
  'linear-gradient(135deg, #db2777 0%, #831843 100%)',
  'linear-gradient(135deg, #ea580c 0%, #9a3412 100%)',
  'linear-gradient(135deg, #059669 0%, #065f46 100%)',
];

export function getSiteFallbackGradient(rawUrl: string): string {
  const key = extractSiteHostname(rawUrl) || rawUrl || 'site';
  let hash = 0;
  for (let i = 0; i < key.length; i++) {
    hash = ((hash << 5) - hash + key.charCodeAt(i)) | 0;
  }
  const idx = Math.abs(hash) % SITE_FALLBACK_GRADIENTS.length;
  return SITE_FALLBACK_GRADIENTS[idx]!;
}

export function renderSearchEngineSvg(id: SearchEngineId): TemplateResult {
  switch (id) {
    case 'google':
      return html`<svg class="bo-inline-icon bo-engine-svg" viewBox="2.5 2.5 19 19" aria-hidden="true"><path fill="#4285F4" d="M20.6 12.2c0-.6-.1-1.3-.2-1.9H12v3.6h4.8c-.2 1.1-.8 2-1.8 2.7v2.2h2.9c1.7-1.6 2.7-3.9 2.7-6.6z"/><path fill="#34A853" d="M12 21c2.4 0 4.5-.8 6-2.2l-2.9-2.2c-.8.5-1.9.9-3.1.9-2.4 0-4.4-1.6-5.1-3.8H3.9v2.3C5.4 19 8.5 21 12 21z"/><path fill="#FBBC05" d="M6.9 13.7c-.2-.5-.3-1.1-.3-1.7s.1-1.2.3-1.7V8H3.9C3.3 9.2 3 10.6 3 12s.3 2.8.9 4l3-2.3z"/><path fill="#EA4335" d="M12 6.5c1.3 0 2.5.5 3.5 1.4l2.6-2.6C16.5 3.8 14.4 3 12 3 8.5 3 5.4 5 3.9 8l3 2.3c.7-2.2 2.7-3.8 5.1-3.8z"/></svg>`;
    case 'bing':
      return html`<svg class="bo-inline-icon bo-engine-svg" viewBox="0 0 24 24" aria-hidden="true"><path fill="#008373" d="M11.97 7.569a.92.92 0 00-.805.863c-.013.195-.01.209.43 1.347 1 2.59 1.242 3.214 1.283 3.302.099.213.237.413.41.592.134.138.222.212.37.311.26.176.39.224 1.405.527.989.295 1.529.49 1.994.723.603.302 1.024.644 1.29 1.051.191.292.36.815.434 1.342.029.206.029.661 0 .847a2.491 2.491 0 01-.376 1.026c-.1.151-.065.126.081-.058.415-.52.838-1.408 1.054-2.213a6.728 6.728 0 00.102-3.012 6.626 6.626 0 00-3.291-4.53 104.157 104.157 0 00-1.322-.698l-.254-.133a737.941 737.941 0 01-1.575-.827c-.548-.29-.78-.406-.846-.426a1.376 1.376 0 00-.29-.045l-.093.01z"/><path fill="#00A4EF" d="M13.164 17.24a4.385 4.385 0 00-.202.125 511.45 511.45 0 00-1.795 1.115 163.087 163.087 0 01-.989.614l-.463.288a99.198 99.198 0 01-1.502.941c-.326.2-.704.334-1.09.387-.18.024-.52.024-.7 0a2.807 2.807 0 01-1.318-.538 3.665 3.665 0 01-.543-.545 2.837 2.837 0 01-.506-1.141 2.161 2.161 0 00-.041-.182c-.008-.008.006.138.032.33.027.199.085.487.147.733.482 1.907 1.85 3.457 3.705 4.195a6.31 6.31 0 001.658.412c.22.025.844.035 1.074.017 1.054-.08 1.972-.393 2.913-.992a325.28 325.28 0 01.937-.596l.384-.244.684-.435.234-.149.009-.005.025-.017.013-.007.172-.11.597-.38c.76-.481.987-.65 1.34-.998.148-.146.37-.394.381-.425.002-.007.042-.068.088-.136a2.49 2.49 0 00.373-1.023 4.181 4.181 0 000-.847 4.336 4.336 0 00-.318-1.137c-.224-.472-.7-.9-1.383-1.245a2.972 2.972 0 00-.406-.181c-.01 0-.646.392-1.413.87a7089.171 7089.171 0 00-1.658 1.031l-.439.274z"/><path fill="#1E6FD9" d="M4.003 14.946l.004 3.33.042.193c.134.604.366 1.04.77 1.445a2.701 2.701 0 001.955.814c.536 0 1-.135 1.479-.43l.703-.435.556-.346V8.003c0-2.306-.004-3.675-.012-3.782a2.734 2.734 0 00-.797-1.765c-.145-.144-.268-.24-.637-.496A1780.102 1780.102 0 015.762.362C5.406.115 5.38.098 5.271.059a.943.943 0 00-1.254.696C4.003.818 4 1.659 4 6.223v5.394H4l.003 3.329z"/></svg>`;
    case 'baidu':
      return html`<svg class="bo-inline-icon bo-engine-svg" viewBox="0 0 24 24" fill="#2932E1" aria-hidden="true"><path d="M9.154 0C7.71 0 6.54 1.658 6.54 3.707c0 2.051 1.171 3.71 2.615 3.71 1.446 0 2.614-1.659 2.614-3.71C11.768 1.658 10.6 0 9.154 0zm7.025.594C14.86.58 13.347 2.589 13.2 3.927c-.187 1.745.25 3.487 2.179 3.735 1.933.25 3.175-1.806 3.422-3.364.252-1.555-.995-3.364-2.362-3.674a1.218 1.218 0 0 0-.261-.03zM3.582 5.535a2.811 2.811 0 0 0-.156.008c-2.118.19-2.428 3.24-2.428 3.24-.287 1.41.686 4.425 3.297 3.864 2.617-.561 2.262-3.68 2.183-4.362-.125-1.018-1.292-2.773-2.896-2.75zm16.534 1.753c-2.308 0-2.617 2.119-2.617 3.616 0 1.43.121 3.425 2.988 3.362 2.867-.063 2.553-3.238 2.553-3.988 0-.745-.62-2.99-2.924-2.99zm-8.264 2.478c-1.424.014-2.708.925-3.323 1.947-1.118 1.868-2.863 3.05-3.112 3.363-.25.309-3.61 2.116-2.864 5.42.746 3.301 3.365 3.237 3.365 3.237s1.93.19 4.171-.31c2.24-.495 4.17.123 4.17.123s5.233 1.748 6.665-1.616c1.43-3.364-.808-5.109-.808-5.109s-2.99-2.306-4.736-4.798c-1.072-1.665-2.348-2.268-3.528-2.257zm-2.234 3.84l1.542.024v8.197H7.758c-1.47-.291-2.055-1.292-2.13-1.462-.072-.173-.488-.976-.268-2.343.635-2.049 2.447-2.196 2.447-2.196h1.81zm3.964 2.39v3.881c.096.413.612.488.612.488h1.614v-4.343h1.689v5.782h-3.915c-1.517-.39-1.59-1.465-1.59-1.465v-4.317zm-5.458 1.147c-.66.197-.978.708-1.05.928-.076.22-.247.78-.1 1.269.294 1.095 1.248 1.144 1.248 1.144h1.37v-3.34z"/></svg>`;
    case 'duckduckgo':
      return html`<svg class="bo-inline-icon bo-engine-svg" viewBox="0 0 24 24" fill="#DE5833" aria-hidden="true"><path d="M12 0C5.37 0 0 5.37 0 12s5.37 12 12 12 12-5.37 12-12S18.63 0 12 0zm0 .984C18.083.984 23.016 5.916 23.016 12S18.084 23.016 12 23.016.984 18.084.984 12C.984 5.917 5.916.984 12 .984zm0 .938C6.434 1.922 1.922 6.434 1.922 12c0 4.437 2.867 8.205 6.85 9.55-.237-.82-.776-2.753-1.6-6.052-1.184-4.741-2.064-8.606 2.379-9.813.047-.011.064-.064.03-.093-.514-.467-1.382-.548-2.233-.38a.06.06 0 0 1-.07-.058c0-.011 0-.023.011-.035.205-.286.572-.507.822-.64a1.843 1.843 0 0 0-.607-.335c-.059-.022-.059-.12-.006-.144.006-.006.012-.012.024-.012 1.749-.233 3.586.292 4.49 1.448.011.011.023.017.035.023 2.968.635 3.509 4.837 3.328 5.998a9.607 9.607 0 0 0 2.346-.576c.746-.286 1.008-.222 1.101-.053.1.193-.018.513-.28.81-.496.567-1.393 1.01-2.974 1.137-.546.044-1.029.024-1.445.006-.789-.035-1.339-.059-1.633.39-.192.298-.041.998 1.487 1.22 1.09.157 2.078.047 2.798-.034.643-.07 1.073-.118 1.172.069.21.402-.996 1.207-3.066 1.224-.158 0-.315-.006-.467-.011-1.283-.065-2.227-.414-2.816-.735a.094.094 0 0 1-.035-.017c-.105-.059-.31.045-.188.267.07.134.444.478 1.004.776-.058.466.087 1.184.338 2l.088-.016c.041-.009.087-.019.134-.025.507-.082.775.012.926.175.717-.536 1.913-1.294 2.03-1.154.583.694.66 2.332.53 2.99-.004.012-.017.024-.04.035-.274.117-1.783-.296-1.783-.511-.059-1.075-.26-1.173-.493-1.225h-.156c.006.006.012.018.018.03l.052.12c.093.257.24 1.063.13 1.26-.112.199-.835.297-1.284.303-.443.006-.543-.158-.637-.408-.07-.204-.103-.675-.103-.95a.857.857 0 0 1 .012-.216c-.134.058-.333.193-.397.281-.017.262-.017.682.123 1.149.07.221-1.518 1.164-1.74.99-.227-.181-.634-1.952-.459-2.67-.187.017-.338.075-.42.191-.367.508.093 2.933.582 3.248.257.169 1.54-.553 2.176-1.095.105.145.305.158.553.158.326-.012.782-.06 1.103-.158.192.45.423.972.613 1.388 4.47-1.032 7.803-5.037 7.803-9.82 0-5.566-4.512-10.078-10.078-10.078zm1.791 5.646c-.42 0-.678.146-.795.332-.023.047.047.094.094.07.14-.075.357-.161.701-.156.328.006.516.09.67.159l.023.01c.041.017.088-.03.059-.065-.134-.18-.332-.35-.752-.35zm-5.078.198a1.24 1.24 0 0 0-.522.082c-.454.169-.67.526-.67.76 0 .051.112.057.141.011.081-.123.21-.31.617-.478.408-.17.73-.146.951-.094.047.012.083-.041.041-.07a.989.989 0 0 0-.558-.211zm5.434 1.423a.651.651 0 0 0-.655.647.652.652 0 0 0 1.307 0 .646.646 0 0 0-.652-.647zm.283.262h.008a.17.17 0 0 1 .17.17c0 .093-.077.17-.17.17a.17.17 0 0 1-.17-.17c0-.09.072-.165.162-.17zm-5.358.076a.752.752 0 0 0-.758.758c0 .42.338.758.758.758s.758-.337.758-.758a.756.756 0 0 0-.758-.758zm.328.303h.01c.112 0 .2.089.2.2 0 .11-.088.197-.2.197a.195.195 0 0 1-.197-.198c0-.107.082-.194.187-.199z"/></svg>`;
    case 'perplexity':
      return html`<svg class="bo-inline-icon bo-engine-svg" viewBox="0 0 24 24" fill="#20808D" aria-hidden="true"><path d="M22.3977 7.0896h-2.3106V.0676l-7.5094 6.3542V.1577h-1.1554v6.1966L4.4904 0v7.0896H1.6023v10.3976h2.8882V24l6.932-6.3591v6.2005h1.1554v-6.0469l6.9318 6.1807v-6.4879h2.8882V7.0896zm-3.4657-4.531v4.531h-5.355l5.355-4.531zm-13.2862.0676 4.8691 4.4634H5.6458V2.6262zM2.7576 16.332V8.245h7.8476l-6.1149 6.1147v1.9723H2.7576zm2.8882 5.0404v-3.8852h.0001v-2.6488l5.7763-5.7764v7.0111l-5.7764 5.2993zm12.7086.0248-5.7766-5.1509V9.0618l5.7766 5.7766v6.5588zm2.8882-5.0652h-1.733v-1.9723L13.3948 8.245h7.8478v8.087z"/></svg>`;
    default:
      return html`<svg class="bo-inline-icon bo-engine-svg" viewBox="2 2 20 20" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><circle cx="12" cy="12" r="9"></circle><line x1="3" y1="12" x2="21" y2="12"></line><path d="M12 3a14 14 0 0 1 0 18a14 14 0 0 1 0-18z"></path></svg>`;
  }
}

export function inferSiteTitleFromUrl(rawUrl: string): string {
  const host = extractSiteHostname(rawUrl);
  if (!host) {
    return '';
  }
  const parts = host.split('.');
  const root = parts.length >= 2 ? parts.slice(-2).join('.') : host;
  return KNOWN_SITE_TITLES[host] || KNOWN_SITE_TITLES[root] ||
      (parts[0] ? parts[0].charAt(0).toUpperCase() + parts[0].slice(1) : host);
}

export function favicon2Url(rawUrl: string): string {
  const normalized = normalizeSiteUrl(rawUrl);
  if (!normalized) {
    return '';
  }
  let origin = '';
  try {
    const parsed = new URL(normalized);
    if (parsed.protocol !== 'http:' && parsed.protocol !== 'https:') {
      return '';
    }
    const host = parsed.hostname.toLowerCase();
    // Local / LAN addresses fall back to Chromium's local favicon cache without
    // requesting Chrome's brown fallback monogram.
    if (host === 'localhost' || host === '127.0.0.1' ||
        host.endsWith('.local') || /^\d+\.\d+\.\d+\.\d+$/.test(host)) {
      return `chrome://favicon2/?size=64&scaleFactor=2x&pageUrl=${encodeURIComponent(normalized)}`;
    }
    origin = parsed.origin;
  } catch {
    return '';
  }
  // Fetch authentic high-res (128px) official site logo through Chromium's
  // chrome://image proxy. Unknown hosts return HTTP 404, cleanly firing @error
  // so we render a refined typographic monogram instead of a brown circle.
  const hdFavicon =
      `https://t0.gstatic.com/faviconV2?client=SOCIAL&type=FAVICON&fallback_opts=TYPE,SIZE,URL&url=${encodeURIComponent(origin)}&size=128`;
  return toWebUiImageUrl(hdFavicon);
}

export function toWebUiImageUrl(rawUrl?: string): string {
  if (!rawUrl) {
    return '';
  }
  if (rawUrl.startsWith('data:') || rawUrl.startsWith('blob:') ||
      rawUrl.startsWith('chrome://')) {
    return rawUrl;
  }
  if (/^https?:\/\//i.test(rawUrl)) {
    return `chrome://image?url=${encodeURIComponent(rawUrl)}&staticEncode=true&encodeType=webp`;
  }
  return '';
}

export function getSiteGlyphText(site: Pick<BrowseokaySite, 'title' | 'url' | 'iconText'>): string {
  const text = (site.iconText || site.title || extractSiteHostname(site.url) || '网').trim();
  return text.slice(0, 2);
}

export function mergeBoConfig(raw?: Partial<BrowseokayNtpConfig> | null): BrowseokayNtpConfig {
  const src = (raw || {}) as Record<string, unknown>;
  const merged = {
    ...DEFAULT_BO_CONFIG,
    ...(raw || {}),
  };
  // Drop legacy fixed-grid & backup fields cleanly.
  const rec = merged as unknown as Record<string, unknown>;
  for (const k of [
         'layoutId', 'customRows', 'customCols', 'autoBackupInterval',
         'autoBackupEnabled', 'autoBackupValue', 'autoBackupUnit',
         'lastAutoBackupAt',
       ]) {
    delete rec[k];
  }
  if (!Array.isArray(merged.favoriteWallpapers)) {
    merged.favoriteWallpapers = [];
  }
  if (!Array.isArray(merged.recentWallpapers)) {
    merged.recentWallpapers = [];
  }
  if (typeof src['showHeader'] !== 'boolean') {
    merged.showHeader = (src['headerMode'] ?? 'logo') !== 'hidden';
  }
  // Legacy 'all', retired 'nasa', and unknown sources rotate through 5K curated.
  if (!['all', 'curated', 'studio', 'solid', 'favorites', 'local',
        'unsplash', 'pixabay', 'wallhaven', 'wikimedia']
           .includes(merged.wallpaperSource)) {
    merged.wallpaperSource = 'curated';
  }
  if (!SEARCH_ENGINES.some(e => e.id === merged.searchEngine)) {
    merged.searchEngine = 'default';
  }
  if (typeof merged.showCornerButton !== 'boolean') {
    merged.showCornerButton = true;
  }
  // Deprecated knobs: kept in the schema, no longer user-configurable.
  merged.iconStyle = 'original';
  merged.labelShadow = true;
  merged.showOneGoogleBar = merged.showOneGoogleBar !== false;
  merged.keepSearchText = false;
  const legacyHideButtons = src['hideSearchButtons'] === true;
  merged.showVoiceSearch = typeof src['showVoiceSearch'] === 'boolean' ?
      src['showVoiceSearch'] :
      !legacyHideButtons;
  merged.showLensSearch = typeof src['showLensSearch'] === 'boolean' ?
      src['showLensSearch'] :
      !legacyHideButtons;
  if (!['auto', '24h', '12h'].includes(merged.headerTimeFormat)) {
    merged.headerTimeFormat = 'auto';
  }
  merged.headerShowSeconds = merged.headerShowSeconds === true;
  merged.headerShowDate = merged.headerShowDate !== false;
  merged.headerShowWeekday = merged.headerShowWeekday !== false;
  merged.headerSubtitle = typeof src['headerSubtitle'] === 'string' ?
      src['headerSubtitle'].slice(0, 48) :
      DEFAULT_BO_CONFIG.headerSubtitle;
  merged.headerSize =
      Math.min(150, Math.max(60, Math.round(merged.headerSize || 100)));
  merged.headerOpacity =
      Math.min(100, Math.max(10, Math.round(merged.headerOpacity ?? 75)));
  merged.headerColor =
      typeof merged.headerColor === 'string' ? merged.headerColor : '';
  merged.headerShadow = merged.headerShadow !== false;
  if (!['slide', 'bounce', 'fade'].includes(merged.pageAnimation)) {
    merged.pageAnimation = 'slide';
  }
  merged.pageLoop = merged.pageLoop !== false;
  if (!['never', 'hourly', 'daily', 'weekly'].includes(
          merged.wallpaperAutoInterval)) {
    merged.wallpaperAutoInterval = 'never';
  }
  if (typeof merged.lastSyncedLocalModifiedAt !== 'number' ||
      !Number.isFinite(merged.lastSyncedLocalModifiedAt)) {
    merged.lastSyncedLocalModifiedAt = 0;
  }
  merged.searchRadius =
      Math.min(28, Math.max(0, Math.round(merged.searchRadius ?? 28)));
  merged.searchOpacity =
      Math.min(100, Math.max(10, Math.round(merged.searchOpacity ?? 50)));
  merged.iconOpacity =
      Math.min(100, Math.max(10, Math.round(merged.iconOpacity ?? 75)));
  merged.gridWidthPct =
      Math.min(100, Math.max(50, Math.round(merged.gridWidthPct || 84)));
  merged.gridColGap =
      Math.min(100, Math.max(16, Math.round(merged.gridColGap ?? 36)));
  merged.gridRowGap =
      Math.min(100, Math.max(16, Math.round(merged.gridRowGap ?? 36)));
  merged.iconSize =
      Math.min(200, Math.max(48, Math.round(merged.iconSize || 72)));
  merged.desktopZoom = Math.min(120, Math.max(80, Math.round(merged.desktopZoom || 100)));
  merged.labelSize = Math.min(20, Math.max(10, Math.round(merged.labelSize || 12)));
  return merged;
}

export function getBrowseokayNtpState(): Promise<BrowseokayNtpState> {
  return sendWithPromise<BrowseokayNtpState>('browseokayNtpGetState');
}

export function listenBrowseokayNtpState(
    callback: (state: BrowseokayNtpState) => void): () => void {
  const listener = addWebUiListener('browseokay-ntp-state-changed', callback);
  return () => {
    removeWebUiListener(listener);
  };
}

export function saveBrowseokayNtpState(
    patch: Record<string, unknown>): Promise<{ok: boolean}> {
  return sendWithPromise<{ok: boolean}>('browseokayNtpSaveState', patch);
}

export function resetAllBrowseokayNtp(): Promise<{ok: boolean}> {
  return sendWithPromise<{ok: boolean}>('browseokayNtpResetAll');
}

export function fetchBrowseokayCollections(): Promise<{
  ok: boolean,
  error?: string,
  data?: {
    collections?: BrowseokayWallpaperCollection[],
    items?: BrowseokayWallpaperItem[],
    sources?: BrowseokayWallpaperSourceInfo[],
    search_enabled?: boolean,
    unsplash_enabled?: boolean,
    pixabay_enabled?: boolean,
  },
}> {
  return sendWithPromise('browseokayNtpFetchCollections');
}

export function fetchBrowseokayDailyWallpaper(source?: WallpaperSource): Promise<{
  ok: boolean,
  error?: string,
  data?: {date?: string, item?: BrowseokayWallpaperItem},
}> {
  return source
      ? sendWithPromise('browseokayNtpFetchDaily', source)
      : sendWithPromise('browseokayNtpFetchDaily');
}

export function fetchBrowseokayRandomWallpaper(opts?: string | {
  tone?: string,
  source?: WallpaperSource,
  exclude?: string,
}): Promise<{
  ok: boolean,
  error?: string,
  data?: {item?: BrowseokayWallpaperItem},
}> {
  return opts
      ? sendWithPromise('browseokayNtpFetchRandom', opts)
      : sendWithPromise('browseokayNtpFetchRandom');
}

function pickRandomWallpaperFromPool(
    pool: BrowseokayWallpaperItem[],
    excludeId?: string): BrowseokayWallpaperItem | null {
  if (pool.length === 0) {
    return null;
  }
  const candidates = excludeId && pool.length > 1
      ? pool.filter(w => w.id !== excludeId)
      : pool;
  const list = candidates.length > 0 ? candidates : pool;
  return list[Math.floor(Math.random() * list.length)] || null;
}

export async function pickNextRotationWallpaper(params: {
  source: WallpaperSource,
  config: BrowseokayNtpConfig,
  currentWallpaper?: BrowseokayWallpaperItem | null,
  daily?: boolean,
}): Promise<{ok: boolean, item?: BrowseokayWallpaperItem, error?: string}> {
  const {source, config, currentWallpaper, daily} = params;
  const excludeId = currentWallpaper?.id;

  if (source === 'favorites') {
    const favs = config.favoriteWallpapers || [];
    const picked = pickRandomWallpaperFromPool(favs, excludeId);
    return picked
        ? {ok: true, item: picked}
        : {ok: false, error: '还没有收藏壁纸，请先收藏喜欢的壁纸'};
  }

  if (source === 'local') {
    const seen = new Set<string>();
    const locals: BrowseokayWallpaperItem[] = [];
    for (const item of [
           ...(currentWallpaper?.type === 'local' ? [currentWallpaper] : []),
           ...(config.favoriteWallpapers || []),
           ...(config.recentWallpapers || []),
         ]) {
      if (item.type === 'local' && !seen.has(item.id)) {
        seen.add(item.id);
        locals.push(item);
      }
    }
    const picked = pickRandomWallpaperFromPool(locals, excludeId);
    return picked
        ? {ok: true, item: picked}
        : {ok: false, error: '还没有上传本地壁纸，请先上传本地图片'};
  }

  if (source === 'solid') {
    const picked =
        pickRandomWallpaperFromPool(SOLID_AND_GRADIENT_WALLPAPERS, excludeId);
    return picked ? {ok: true, item: picked} : {ok: false, error: '暂无纯色壁纸'};
  }

  let resolvedSource: WallpaperSource = source;
  if (resolvedSource === 'all') {
    const onlineSources: WallpaperSource[] =
        ['curated', 'studio', 'unsplash', 'wallhaven', 'wikimedia'];
    resolvedSource =
        onlineSources[Math.floor(Math.random() * onlineSources.length)]!;
  }

  if (resolvedSource === 'studio') {
    const res = await fetchBrowseokayCollections();
    const studioItems = (res.data?.items || []).filter(
        i => i.type === 'image' && i.id.startsWith('studio-'));
    const picked = pickRandomWallpaperFromPool(studioItems, excludeId);
    return picked
        ? {ok: true, item: picked}
        : {ok: false, error: res.error || '获取设计精选壁纸失败'};
  }

  const res = daily
      ? await fetchBrowseokayDailyWallpaper(resolvedSource)
      : await fetchBrowseokayRandomWallpaper({
          source: resolvedSource,
          exclude: excludeId,
        });
  if (res.ok && res.data?.item) {
    return {ok: true, item: res.data.item};
  }
  return {ok: false, error: res.error || '获取壁纸失败'};
}

export function searchBrowseokayWallpapers(params: string | {
  q?: string,
  source?: WallpaperSource,
  color?: string,
  category?: string,
  page?: number,
}): Promise<{
  ok: boolean,
  error?: string,
  data?: {items?: BrowseokayWallpaperItem[], total_hits?: number},
}> {
  return sendWithPromise('browseokayNtpSearchWallpapers', params);
}

// Reports an applied Unsplash photo to Unsplash's download endpoint, as
// required by the Unsplash API guidelines. No-op for other providers.
export function trackBrowseokayWallpaperUse(
    item: BrowseokayWallpaperItem|null|undefined): void {
  if (!item || !item.id.startsWith('unsplash-')) {
    return;
  }
  void sendWithPromise('browseokayNtpTrackWallpaper', item.id).catch(() => {});
}

export function openBrowseokayCustomize(
    pending?: BrowseokayPendingAction): Promise<{ok: boolean}> {
  return pending
      ? sendWithPromise('browseokayNtpOpenCustomize', pending)
      : sendWithPromise('browseokayNtpOpenCustomize');
}

export function saveBrowseokayLocalAsset(
    kind: 'wallpaper' | 'icon',
    dataUrl: string): Promise<{ok: boolean, url?: string, error?: string}> {
  return sendWithPromise('browseokayNtpSaveLocalAsset', kind, dataUrl);
}

export function clearBrowseokayPendingAction(): Promise<{ok: boolean}> {
  return sendWithPromise('browseokayNtpClearPendingAction');
}

export function fetchBrowseokaySiteTitle(
    url: string): Promise<{ok: boolean, title?: string}> {
  return sendWithPromise('browseokayNtpFetchSiteTitle', url);
}

export function getBrowseokayAccountStatus(): Promise<BrowseokayAccountStatus> {
  return sendWithPromise('browseokayNtpGetAccountStatus');
}

export function listenBrowseokayAccountStatus(
    callback: (acct: BrowseokayAccountStatus) => void): () => void {
  const listener = addWebUiListener('browseokay-account-changed', callback);
  return () => {
    removeWebUiListener(listener);
  };
}

export function sendBrowseokaySitePreview(
    preview: BrowseokaySitePreview | null): void {
  const ch = (globalThis as {
    chrome?: {send?: (msg: string, args: unknown[]) => void},
  }).chrome;
  if (!ch?.send) {
    return;
  }
  if (preview) {
    ch.send(
        'browseokayNtpPreviewSite',
        [preview.index, preview.childIndex, preview.site]);
  } else {
    ch.send('browseokayNtpPreviewSite', [-1, -1, null]);
  }
}

export function listenBrowseokaySitePreview(
    callback: (preview: BrowseokaySitePreview | null) => void): () => void {
  const listener = addWebUiListener(
      'browseokay-ntp-site-preview',
      (payload: BrowseokaySitePreview | null) => {
        callback(payload && typeof payload === 'object' ? payload : null);
      });
  return () => {
    removeWebUiListener(listener);
  };
}

export function startBrowseokaySignIn(): Promise<{ok: boolean}> {
  return sendWithPromise('browseokayNtpStartSignIn');
}

export function fetchBrowseokayCloudState(): Promise<{
  ok: boolean,
  status?: number,
  error?: string,
  data?: BrowseokayCloudStateRecord,
}> {
  return sendWithPromise('browseokayNtpCloudFetch');
}

export function pushBrowseokayCloudState(
    payload: BrowseokaySyncPayload,
    baseVersion: number,
    force = false,
    autoBackup = false): Promise<{
  ok: boolean,
  status?: number,
  conflict?: boolean,
  error?: string,
  current?: BrowseokayCloudStateRecord,
  data?: {version: number, updated_at: string},
}> {
  return sendWithPromise(
      'browseokayNtpCloudPush', payload, baseVersion, force, autoBackup);
}

export function buildSyncPayload(state: BrowseokayNtpState): BrowseokaySyncPayload {
  const cfg = mergeBoConfig(state.config);
  // Strip device-local sync counters from payload so checksums match cleanly.
  const {
    lastSyncVersion: _v,
    lastSyncAt: _a,
    localModifiedAt: _m,
    lastSyncedLocalModifiedAt: _sm,
    wallpaperLastRotatedAt: _r,
    ...syncCfg
  } = cfg;
  let wallpaper: BrowseokayWallpaperItem|null = state.wallpaper;
  if (wallpaper) {
    if (wallpaper.type === 'local' &&
        ((wallpaper.url || '').length > 220000 ||
         wallpaper.url?.startsWith('data:') ||
         wallpaper.url?.startsWith('chrome://browseokay-asset/'))) {
      // Do not bloat cloud JSON with local upload blobs or machine-local URLs.
      wallpaper = null;
    } else if (wallpaper.local_url !== undefined) {
      const {local_url: _lu, ...rest} = wallpaper;
      wallpaper = rest;
    }
  }
  const sites = (Array.isArray(state.sites) ? state.sites : DEFAULT_BO_SITES)
      .slice(0, 120);
  return {
    wallpaper,
    dim: typeof state.dim === 'number' ? state.dim : 18,
    blur: typeof state.blur === 'number' ? state.blur : 0,
    minimalMode: state.minimalMode,
    showClock: state.showClock,
    dailyWallpaper: state.dailyWallpaper,
    dailyLastDate: '',
    config: syncCfg,
    sites,
  };
}

export function isSiteFolder(item?: BrowseokaySite | null): boolean {
  return Boolean(item && item.type === 'folder' && Array.isArray(item.children));
}

export function flattenAllSites(items?: BrowseokaySite[] | null): BrowseokaySite[] {
  if (!Array.isArray(items)) {
    return [];
  }
  const out: BrowseokaySite[] = [];
  for (const item of items) {
    if (isSiteFolder(item)) {
      for (const child of item.children!) {
        out.push(child);
      }
    } else if (item && item.url) {
      out.push(item);
    }
  }
  return out;
}

function stableSiteKey(site: BrowseokaySite): string {
  if (isSiteFolder(site)) {
    return `folder:${site.id || site.title || ''}`;
  }
  return normalizeSiteUrl(site.url).toLowerCase().replace(/\/+$/, '');
}

export function statesMeaningfullyDiffer(
    localState: BrowseokayNtpState,
    cloudPayload?: BrowseokaySyncPayload | null): boolean {
  if (!cloudPayload) {
    return false;
  }
  const a = buildSyncPayload(localState);
  const b = buildSyncPayload({
    wallpaper: cloudPayload.wallpaper ?? null,
    config: cloudPayload.config ?? {},
    sites: cloudPayload.sites ?? DEFAULT_BO_SITES,
    dim: typeof cloudPayload.dim === 'number' ? cloudPayload.dim : 18,
    blur: typeof cloudPayload.blur === 'number' ? cloudPayload.blur : 0,
    minimalMode: cloudPayload.minimalMode,
    showClock: cloudPayload.showClock,
    dailyWallpaper: cloudPayload.dailyWallpaper,
    dailyLastDate: cloudPayload.dailyLastDate || '',
  });
  return JSON.stringify(a) !== JSON.stringify(b);
}

export function mergeBrowseokayStates(
    localState: BrowseokayNtpState,
    cloudPayload: BrowseokaySyncPayload): BrowseokaySyncPayload {
  const localNorm = buildSyncPayload(localState);
  const localSites = localNorm.sites || [];
  const cloudSites = Array.isArray(cloudPayload.sites) ? cloudPayload.sites : [];
  const seenFolders = new Set(
      localSites.filter(s => isSiteFolder(s)).map(stableSiteKey));
  const seenLeafUrls = new Set(
      flattenAllSites(localSites).map(stableSiteKey).filter(Boolean));
  const mergedSites = [...localSites];
  for (const item of cloudSites) {
    if (isSiteFolder(item)) {
      const folderKey = stableSiteKey(item);
      if (folderKey && seenFolders.has(folderKey)) {
        continue;
      }
      const nextChildren: BrowseokaySite[] = [];
      for (const child of item.children || []) {
        const ck = stableSiteKey(child);
        if (ck && !seenLeafUrls.has(ck)) {
          seenLeafUrls.add(ck);
          nextChildren.push(child);
        }
      }
      if (nextChildren.length >= 2) {
        if (folderKey) {
          seenFolders.add(folderKey);
        }
        mergedSites.push({...item, children: nextChildren});
      } else if (nextChildren.length === 1) {
        mergedSites.push(nextChildren[0]!);
      }
      continue;
    }
    const key = stableSiteKey(item);
    if (key && !seenLeafUrls.has(key)) {
      seenLeafUrls.add(key);
      mergedSites.push(item);
    }
  }
  const mergedConfig: Partial<BrowseokayNtpConfig> = {
    ...DEFAULT_BO_CONFIG,
    ...(cloudPayload.config || {}),
    ...(localNorm.config || {}),
  };
  return {
    wallpaper: localNorm.wallpaper || cloudPayload.wallpaper || null,
    dim: localNorm.wallpaper ? localNorm.dim : (cloudPayload.dim ?? localNorm.dim),
    blur: localNorm.wallpaper ? localNorm.blur : (cloudPayload.blur ?? localNorm.blur),
    minimalMode: localNorm.minimalMode,
    showClock: localNorm.showClock,
    dailyWallpaper: localNorm.dailyWallpaper || cloudPayload.dailyWallpaper,
    dailyLastDate: localNorm.dailyLastDate || cloudPayload.dailyLastDate || '',
    config: mergedConfig,
    sites: mergedSites.slice(0, 120),
  };
}
