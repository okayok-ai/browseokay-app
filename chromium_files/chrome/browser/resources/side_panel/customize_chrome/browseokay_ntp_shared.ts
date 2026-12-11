// Copyright 2026 Okayok AI

// eslint-disable-next-line no-restricted-imports
import {addWebUiListener, removeWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';
import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {TemplateResult} from 'chrome://resources/lit/v3_0/lit.rollup.js';

export type HeaderMode = 'logo' | 'clock' | 'hidden';
export type ShortcutMode = 'custom' | 'top';
export type IconDensity = 'compact' | 'normal' | 'relaxed';
export type IconStyle = 'original' | 'dark' | 'tinted';
export type IconMode = 'default' | 'solid' | 'mono' | 'custom';
export type WallpaperSource = 'all' | 'curated' | 'unsplash' | 'pixabay' |
    'wallhaven' | 'nasa' | 'wikimedia';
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
  layoutId: string;
  customRows: number;
  customCols: number;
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
  keepSearchText: boolean;
  hideSearchButtons: boolean;
  wallpaperAutoInterval: WallpaperAutoInterval;
  wallpaperLastRotatedAt: number;
  openSearchNewTab: boolean;
  desktopZoom: number;
  showPageArrows: boolean;
  cloudSyncEnabled: boolean;
  lastSyncVersion: number;
  lastSyncAt: string;
  localModifiedAt: number;
  showHeader: boolean;
  searchEngine: SearchEngineId;
  showCornerButton: boolean;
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

export interface BrowseokaySnapshotSummary {
  id: string;
  kind: 'manual' | 'auto';
  label: string;
  version: number;
  site_count: number;
  created_at: string;
}

export interface BrowseokayPendingAction {
  action: 'edit-site' | 'add-site' | 'overview';
  index?: number;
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
  '#e05a47',
  '#e69d2e',
  '#f5dc52',
  '#6ab05a',
  '#53b6c9',
  '#4b96eb',
  '#6b4fc4',
];

export const LAYOUT_PRESETS = [
  {id: '2x4', rows: 2, cols: 4, label: '2×4', isCustom: false},
  {id: '2x5', rows: 2, cols: 5, label: '2×5', isCustom: false},
  {id: '2x6', rows: 2, cols: 6, label: '2×6', isCustom: false},
  {id: '2x7', rows: 2, cols: 7, label: '2×7', isCustom: false},
  {id: '3x3', rows: 3, cols: 3, label: '3×3', isCustom: false},
  {id: 'custom', rows: 3, cols: 7, label: '自定义', isCustom: true},
];

const LEGACY_LAYOUT_DIMS: Record<string, {rows: number, cols: number}> = {
  '3x6': {rows: 3, cols: 6},
  '3x7': {rows: 3, cols: 7},
};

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
  searchOpacity: 94,
  showOneGoogleBar: true,
  showCards: false,
  showRandomFab: false,
  showShortcuts: true,
  shortcutMode: 'custom',
  openSiteNewTab: false,
  layoutId: 'custom',
  customRows: 3,
  customCols: 7,
  iconDensity: 'normal',
  iconStyle: 'original',
  iconRadius: 50,
  iconSize: 64,
  iconOpacity: 100,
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
  keepSearchText: false,
  hideSearchButtons: false,
  wallpaperAutoInterval: 'never',
  wallpaperLastRotatedAt: 0,
  openSearchNewTab: false,
  desktopZoom: 100,
  showPageArrows: false,
  cloudSyncEnabled: true,
  lastSyncVersion: 0,
  lastSyncAt: '',
  localModifiedAt: 0,
  showHeader: true,
  searchEngine: 'default',
  showCornerButton: true,
};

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
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><circle cx="12" cy="12" r="7.5"/><path d="M12 6.5v11M6.8 9.2l10.4 5.6M17.2 9.2L6.8 14.8"/></svg>`,
  },
  {
    key: 'claude',
    hosts: ['claude.ai', 'anthropic.com'],
    title: 'Claude',
    bg: '#d97757',
    fg: '#ffffff',
    darkFg: '#f59e0b',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 4v16M5.5 7.5l13 9M18.5 7.5l-13 9"/></svg>`,
  },
  {
    key: 'deepseek',
    hosts: ['chat.deepseek.com', 'deepseek.com'],
    title: 'DeepSeek',
    bg: 'linear-gradient(145deg, #5b7bff 0%, #3b5bfd 100%)',
    fg: '#ffffff',
    darkFg: '#818cf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M19.8 11.4c-.3-2.9-2.5-5.2-5.3-5.6-1.9-.3-3.6.3-4.9 1.4-1.1-.4-2.5-.2-3.5.7-.9.8-1.2 2-.8 3.2-1.1 1.1-1.4 2.8-.7 4.3.9 1.8 3 2.8 5.2 2.8h5.7c2.9 0 5-2 5.2-4.8.1-.7 0-1.4-.2-2h-.7zm-6.1 4c-1.8 0-3.3-1.4-3.3-3.1 0-1.6 1.3-2.9 3-3 .4 0 .7.3.7.7s-.3.7-.7.7c-.9.1-1.6.8-1.6 1.6 0 .9.8 1.7 1.9 1.7 1.2 0 2.1-.8 2.3-1.9.1-.4.4-.6.8-.5.4.1.6.4.5.8-.3 1.7-1.8 3-3.6 3z"/></svg>`,
  },
  {
    key: 'grok',
    hosts: ['grok.com'],
    title: 'Grok',
    bg: '#111114',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M15.8 6.8A6.5 6.5 0 1 0 18.2 14"/><path d="M6.2 17.8L18.5 5.5"/></svg>`,
  },
  {
    key: 'doubao',
    hosts: ['doubao.com'],
    title: '豆包',
    bg: 'linear-gradient(145deg, #3b82f6 0%, #2563eb 100%)',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><circle cx="12" cy="12" r="7.5" fill="currentColor" fill-opacity="0.2" stroke="currentColor" stroke-width="1.8"/><circle cx="9.6" cy="11.2" r="1.2" fill="currentColor"/><circle cx="14.4" cy="11.2" r="1.2" fill="currentColor"/><path d="M9.4 14.5c.8.8 1.7 1.2 2.6 1.2s1.8-.4 2.6-1.2" stroke="currentColor" stroke-width="1.7" stroke-linecap="round"/></svg>`,
  },
  {
    key: 'qianwen',
    hosts: ['qianwen.com', 'tongyi.aliyun.com'],
    title: '通义千问',
    bg: 'linear-gradient(145deg, #746cff 0%, #5548f5 100%)',
    fg: '#ffffff',
    darkFg: '#a78bfa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M12 4.5l6.4 3.7v7.4L12 19.3l-6.4-3.7V8.2L12 4.5z"/><path d="M12 8.2v7.6M8.7 10.1l6.6 3.8M15.3 10.1l-6.6 3.8"/></svg>`,
  },
  {
    key: 'github',
    hosts: ['github.com'],
    title: 'GitHub',
    bg: '#24292f',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 2.2a9.8 9.8 0 0 0-3.1 19.1c.49.09.67-.21.67-.47v-1.7c-2.73.59-3.31-1.31-3.31-1.31-.45-1.13-1.09-1.43-1.09-1.43-.89-.61.07-.6.07-.6.98.07 1.5 1.01 1.5 1.01.87 1.5 2.29 1.07 2.85.82.09-.63.34-1.07.62-1.31-2.18-.25-4.47-1.09-4.47-4.85 0-1.07.38-1.95 1.01-2.64-.1-.25-.44-1.25.1-2.6 0 0 .82-.26 2.7 1.01a9.4 9.4 0 0 1 4.92 0c1.88-1.27 2.7-1.01 2.7-1.01.54 1.35.2 2.35.1 2.6.63.69 1.01 1.57 1.01 2.64 0 3.77-2.29 4.6-4.48 4.84.35.3.67.9.67 1.82v2.7c0 .26.18.56.68.47A9.8 9.8 0 0 0 12 2.2z"/></svg>`,
  },
  {
    key: 'vercel',
    hosts: ['vercel.com'],
    title: 'Vercel',
    bg: '#0a0a0c',
    fg: '#ffffff',
    darkFg: '#ffffff',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><polygon points="12 4.5 21 19.5 3 19.5"/></svg>`,
  },
  {
    key: 'cloudflare',
    hosts: ['dash.cloudflare.com', 'cloudflare.com'],
    title: 'Cloudflare',
    bg: 'linear-gradient(145deg, #fb923c 0%, #ea580c 100%)',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M6.4 17.6h11.3a3.3 3.3 0 0 0 .5-6.56A5.2 5.2 0 0 0 7.7 9.3a3.9 3.9 0 0 0-1.3 8.3z"/></svg>`,
  },
  {
    key: 'volcengine',
    hosts: ['console.volcengine.com', 'volcengine.com'],
    title: '火山引擎',
    bg: '#ffffff',
    fg: '#1664ff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M4.2 17.6L9.4 6.8l3.1 6 2.2-3.8 5.1 8.6H4.2z" fill="currentColor"/><path d="M12.5 12.8l2.2-3.8 5.1 8.6h-5.3l-2-4.8z" fill="#ff5e36" fill-opacity="0.88"/></svg>`,
  },
  {
    key: 'tencentcloud',
    hosts: ['console.cloud.tencent.com', 'cloud.tencent.com'],
    title: '腾讯云',
    bg: '#ffffff',
    fg: '#006eff',
    darkFg: '#38bdf8',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M7.2 17.4h9.4a3.6 3.6 0 0 0 .6-7.14A5.1 5.1 0 0 0 7.4 8.6a4.2 4.2 0 0 0-.2 8.8z"/></svg>`,
  },
  {
    key: 'figma',
    hosts: ['figma.com'],
    title: 'Figma',
    bg: '#1e1e1e',
    fg: '#ffffff',
    darkFg: '#ffffff',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M9.5 4h2.5v5H9.5a2.5 2.5 0 0 1 0-5z" fill="#f24e1e"/><path d="M12 4h2.5a2.5 2.5 0 0 1 0 5H12V4z" fill="#ff7262"/><path d="M9.5 9H12v5H9.5a2.5 2.5 0 0 1 0-5z" fill="#a259ff"/><circle cx="14.5" cy="11.5" r="2.5" fill="#1abcfe"/><path d="M9.5 14H12v2.5a2.5 2.5 0 1 1-2.5-2.5z" fill="#0acf83"/></svg>`,
  },
  {
    key: 'linear',
    hosts: ['linear.app'],
    title: 'Linear',
    bg: 'linear-gradient(145deg, #6e7bf2 0%, #4e59c7 100%)',
    fg: '#ffffff',
    darkFg: '#a5b4fc',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.1" stroke-linecap="round"><circle cx="12" cy="12" r="8"/><path d="M5.4 14.2l8.8-8.8"/><path d="M7.6 17.6l10-10"/></svg>`,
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
    hosts: ['feishu.cn'],
    title: '飞书',
    bg: '#ffffff',
    fg: '#1456f0',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none"><path d="M4.5 7.4l7.8 4.5-3.4 5.9L4.5 7.4z" fill="#00d6b9"/><path d="M12.3 11.9l7.2-4.4-5.7 9.8-4.9.5 3.4-5.9z" fill="#3370ff"/><path d="M9 17.8l10.5-10.3-4 10.6-6.5-.3z" fill="#1456f0" fill-opacity="0.9"/></svg>`,
  },
  {
    key: 'youtube',
    hosts: ['youtube.com', 'youtu.be'],
    title: 'YouTube',
    bg: 'linear-gradient(145deg, #ff2a2a 0%, #dc2626 100%)',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M19.8 7.5a2.3 2.3 0 0 0-1.6-1.6C16.8 5.5 12 5.5 12 5.5s-4.8 0-6.2.4a2.3 2.3 0 0 0-1.6 1.6C3.8 8.9 3.8 12 3.8 12s0 3.1.4 4.5a2.3 2.3 0 0 0 1.6 1.6c1.4.4 6.2.4 6.2.4s4.8 0 6.2-.4a2.3 2.3 0 0 0 1.6-1.6c.4-1.4.4-4.5.4-4.5s0-3.1-.4-4.5zM10.4 14.8V9.2L15.2 12l-4.8 2.8z"/></svg>`,
  },
  {
    key: 'bilibili',
    hosts: ['bilibili.com'],
    title: '哔哩哔哩',
    bg: 'linear-gradient(145deg, #fb7299 0%, #e14d7b 100%)',
    fg: '#ffffff',
    darkFg: '#f472b6',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M8.5 4.5l2.5 2.5M15.5 4.5L13 7"/><rect x="4" y="7" width="16" height="12" rx="3.5"/><path d="M9 12v2M15 12v2"/></svg>`,
  },
  {
    key: 'x',
    hosts: ['x.com', 'twitter.com'],
    title: 'X',
    bg: '#09090b',
    fg: '#ffffff',
    darkFg: '#ffffff',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M18.2 4h2.9l-6.3 7.2L22 20h-5.8l-4.5-5.9L6.5 20H3.6l6.7-7.7L3.4 4h6l4.1 5.4L18.2 4zm-1 14.4h1.6L8.9 5.5H7.2l10 12.9z"/></svg>`,
  },
  {
    key: 'zhihu',
    hosts: ['zhihu.com'],
    title: '知乎',
    bg: '#1772f6',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M5 7h6.5v1.8H9.2v2.7h2.7v1.8H9.2l-.3 1.2 2.8 3.2-1.4 1.3-2.1-2.5c-.6 1.2-1.4 2.2-2.4 3l-1.3-1.4c1.5-1.2 2.4-2.8 2.7-4.8H4.6v-1.8h2.8V8.8H5V7zm8.5.5H19v10.8h-5.5V7.5zm1.8 1.8v7.2h1.9V9.3h-1.9z"/></svg>`,
  },
  {
    key: 'notion',
    hosts: ['notion.so', 'notion.site'],
    title: 'Notion',
    bg: '#ffffff',
    fg: '#18181b',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linejoin="round"><path d="M5.2 6.4l10.8-1 2.8 2V18l-10.8 1-2.8-2V6.4z"/><path d="M9.2 15.8V9.6l4.8 5.8V9.2" stroke-linecap="round"/></svg>`,
  },
  {
    key: 'perplexity',
    hosts: ['perplexity.ai'],
    title: 'Perplexity',
    bg: '#15343b',
    fg: '#20b8cd',
    darkFg: '#2dd4bf',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M12 3.5v17M6.5 7l5.5 4.2L17.5 7M6.5 16.5L12 12l5.5 4.5M5 11.5h14"/></svg>`,
  },
  {
    key: 'stripe',
    hosts: ['dashboard.stripe.com', 'stripe.com'],
    title: 'Stripe',
    bg: 'linear-gradient(145deg, #635bff 0%, #4f46e5 100%)',
    fg: '#ffffff',
    darkFg: '#a5b4fc',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M14.8 9.2c-1.8-.5-2.6-.8-2.6-1.4 0-.5.5-.8 1.3-.8 1.1 0 2.3.4 3.1.8l.5-2.8C16.2 4.5 14.9 4 13.4 4c-2.6 0-4.4 1.4-4.4 3.7 0 2.4 2 3.2 3.9 3.7 1.6.4 2.2.8 2.2 1.4 0 .6-.6 1-1.6 1-1.3 0-2.7-.5-3.6-1l-.5 2.9c1 .6 2.5 1 4 1 2.8 0 4.6-1.4 4.6-3.8 0-2.5-1.8-3.3-3.2-3.7z"/></svg>`,
  },
  {
    key: 'appstore',
    hosts: ['appstoreconnect.apple.com', 'apple.com'],
    title: 'App Store',
    bg: 'linear-gradient(145deg, #2ca8ff 0%, #0066eb 100%)',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.1" stroke-linecap="round"><path d="M12 5.2L6.8 14.8M12 5.2l5.2 9.6M5.2 14.8h13.6M8.5 17.6l-1 1.6M15.5 17.6l1 1.6"/></svg>`,
  },
  {
    key: 'tencentvideo',
    hosts: ['v.qq.com'],
    title: '腾讯视频',
    bg: '#ffffff',
    fg: '#ff6000',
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
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 4.5L14.3 6.3 12 8.1 9.7 6.3 12 4.5zm0 5.4l4.8-3.8 1.6 1.3L12 12.5 5.6 7.4l1.6-1.3L12 9.9zm0 5.4l7-5.5 1.6 1.3L12 18.2 3.4 11.1 5 9.8l7 5.5z"/></svg>`,
  },
  {
    key: 'qqmail',
    hosts: ['mail.qq.com'],
    title: 'QQ邮箱',
    bg: 'linear-gradient(145deg, #2a85ff 0%, #1463e6 100%)',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linejoin="round"><rect x="4" y="6.5" width="16" height="11" rx="2"/><path d="M4.8 7.5L12 12.8l7.2-5.3"/></svg>`,
  },
  {
    key: 'translate',
    hosts: ['translate.google.com'],
    title: 'Google 翻译',
    bg: '#ffffff',
    fg: '#1a73e8',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M4.5 6.8h8M8.5 5v1.8M6.2 6.8c.4 2.4 1.9 4.5 4.2 6"/><path d="M10.4 6.8c-.6 2.5-2.1 4.5-4.3 5.9"/><path d="M12.5 18l3.5-8.5 3.5 8.5M13.6 15.5h4.8"/></svg>`,
  },
  {
    key: 'docker',
    hosts: ['hub.docker.com', 'docker.com'],
    title: 'Docker Hub',
    bg: '#1d63ed',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M5 12.6h11.6a3.7 3.7 0 0 0 3.1-1.9c-.6-.4-1.4-.5-2-.2-.2-.7-.7-1.4-1.4-1.8-.5.6-.7 1.3-.6 2H5v1.9zm1.2-3h2.2V7.8H6.2v1.8zm2.8 0h2.2V7.8H9v1.8zm2.8 0H14V7.8h-2.2v1.8zm-2.8-2.4h2.2V5.4H9v1.8zm2.8 0H14V5.4h-2.2v1.8zM3.8 13.6c.4 3 2.8 5 6.8 5 4.6 0 7.7-2.2 8.7-5.6H3.8v.6z"/></svg>`,
  },
  {
    key: 'npm',
    hosts: ['npmjs.com'],
    title: 'npm',
    bg: '#cb3837',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M4 7.5v9h4.2v-6.6h2.2v6.6h2V7.5H4zm9.6 0v9h2.2v-6.6h2.2v4.4h-2.2v2.2H20v-9h-6.4z"/></svg>`,
  },
  {
    key: 'taobao',
    hosts: ['taobao.com'],
    title: '淘宝',
    bg: 'linear-gradient(145deg, #ff7a00 0%, #ff5000 100%)',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M7.5 8.5h9l.9 9.5H6.6l.9-9.5z"/><path d="M9.6 8.5V7a2.4 2.4 0 0 1 4.8 0v1.5"/></svg>`,
  },
  {
    key: 'jd',
    hosts: ['jd.com'],
    title: '京东',
    bg: '#e1251b',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M7.5 6.8h8.8l-.8 10.2H6.8l.7-10.2z"/><path d="M9.8 6.8V5.6a2.2 2.2 0 0 1 4.4 0v1.2"/><path d="M10.5 11.4h3"/></svg>`,
  },
  {
    key: 'xiaohongshu',
    hosts: ['xiaohongshu.com'],
    title: '小红书',
    bg: '#ff2442',
    fg: '#ffffff',
    darkFg: '#fb7185',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M6.5 6.5h9.5a1.5 1.5 0 0 1 1.5 1.5v8.5a1.5 1.5 0 0 1-1.5 1.5H6.5a1.5 1.5 0 0 1-1.5-1.5V8a1.5 1.5 0 0 1 1.5-1.5z"/><path d="M9 10.2h6M9 13.8h4"/></svg>`,
  },
  {
    key: 'baidu',
    hosts: ['baidu.com'],
    title: '百度',
    bg: '#ffffff',
    fg: '#2932e1',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><ellipse cx="8.4" cy="7.6" rx="1.5" ry="2"/><ellipse cx="12" cy="6.6" rx="1.5" ry="2"/><ellipse cx="15.6" cy="7.6" rx="1.5" ry="2"/><ellipse cx="6.2" cy="11.2" rx="1.4" ry="1.8"/><path d="M12 10.6c-2.6 0-4.8 2.1-4.8 4.4 0 1.9 1.4 3 3.2 3 .8 0 1.1-.2 1.6-.2s.8.2 1.6.2c1.8 0 3.2-1.1 3.2-3 0-2.3-2.2-4.4-4.8-4.4z"/></svg>`,
  },
];

export const DEFAULT_BO_SITES: BrowseokaySite[] = [
  // Row 1: Search & AI
  {title: 'Google', url: 'https://google.com', brandKey: 'google'},
  {title: 'ChatGPT', url: 'https://chatgpt.com', brandKey: 'openai'},
  {title: 'Claude', url: 'https://claude.ai', brandKey: 'claude'},
  {title: 'DeepSeek', url: 'https://chat.deepseek.com', brandKey: 'deepseek'},
  {title: 'Grok', url: 'https://grok.com', brandKey: 'grok'},
  {title: '豆包', url: 'https://www.doubao.com', brandKey: 'doubao'},
  {title: '通义千问', url: 'https://www.qianwen.com', brandKey: 'qianwen'},
  // Row 2: Dev & Cloud
  {title: 'GitHub', url: 'https://github.com', brandKey: 'github'},
  {title: 'Vercel', url: 'https://vercel.com', brandKey: 'vercel'},
  {title: 'Cloudflare', url: 'https://dash.cloudflare.com', brandKey: 'cloudflare'},
  {title: '火山引擎', url: 'https://console.volcengine.com', brandKey: 'volcengine'},
  {title: '腾讯云', url: 'https://console.cloud.tencent.com', brandKey: 'tencentcloud'},
  {title: 'Figma', url: 'https://figma.com', brandKey: 'figma'},
  {title: 'Linear', url: 'https://linear.app', brandKey: 'linear'},
  // Row 3: Work & Media
  {title: 'Gmail', url: 'https://mail.google.com', brandKey: 'gmail'},
  {title: '语雀', url: 'https://www.yuque.com', brandKey: 'yuque'},
  {title: '飞书', url: 'https://www.feishu.cn', brandKey: 'feishu'},
  {title: 'YouTube', url: 'https://youtube.com', brandKey: 'youtube'},
  {title: '哔哩哔哩', url: 'https://www.bilibili.com', brandKey: 'bilibili'},
  {title: 'X', url: 'https://x.com', brandKey: 'x'},
  {title: '知乎', url: 'https://www.zhihu.com', brandKey: 'zhihu'},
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
  return `chrome://favicon2/?size=64&scaleFactor=2x&showFallbackMonogram=&pageUrl=${encodeURIComponent(normalized)}`;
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
  const merged = {
    ...DEFAULT_BO_CONFIG,
    ...(raw || {}),
  };
  if (!Array.isArray(merged.favoriteWallpapers)) {
    merged.favoriteWallpapers = [];
  }
  if (!Array.isArray(merged.recentWallpapers)) {
    merged.recentWallpapers = [];
  }
  // Migrations for fields kept only for backward compatibility with older
  // clients syncing through the cloud: never delete them, just derive.
  if (typeof raw?.showHeader !== 'boolean') {
    merged.showHeader = (raw?.headerMode ?? 'logo') !== 'hidden';
  }
  // Legacy 'all', retired 'nasa', and unknown sources rotate through 5K curated.
  if (!['curated', 'unsplash', 'pixabay', 'wallhaven', 'wikimedia']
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
  merged.showOneGoogleBar = false;
  if (!['slide', 'bounce', 'fade'].includes(merged.pageAnimation)) {
    merged.pageAnimation = 'slide';
  }
  if (!['never', 'hourly', 'daily', 'weekly'].includes(
          merged.wallpaperAutoInterval)) {
    merged.wallpaperAutoInterval = 'never';
  }
  merged.desktopZoom = Math.min(120, Math.max(80, Math.round(merged.desktopZoom || 100)));
  merged.labelSize = Math.min(20, Math.max(10, Math.round(merged.labelSize || 12)));
  return merged;
}

export function getLayoutDims(config: BrowseokayNtpConfig): {rows: number, cols: number} {
  if (config.layoutId === 'custom') {
    return {
      rows: Math.min(5, Math.max(1, config.customRows || 3)),
      cols: Math.min(9, Math.max(3, config.customCols || 7)),
    };
  }
  const found = LAYOUT_PRESETS.find(p => p.id === config.layoutId);
  if (found) {
    return {rows: found.rows, cols: found.cols};
  }
  if (LEGACY_LAYOUT_DIMS[config.layoutId]) {
    return LEGACY_LAYOUT_DIMS[config.layoutId]!;
  }
  return {rows: 3, cols: 7};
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

export function listBrowseokaySnapshots(): Promise<{
  ok: boolean,
  error?: string,
  data?: {
    manual: BrowseokaySnapshotSummary[],
    auto: BrowseokaySnapshotSummary[],
    current_version: number,
  },
}> {
  return sendWithPromise('browseokayNtpListSnapshots');
}

export function createBrowseokaySnapshot(
    kind: 'manual' | 'auto' = 'manual',
    label = '',
    payload?: BrowseokaySyncPayload): Promise<{
  ok: boolean,
  error?: string,
  data?: BrowseokaySnapshotSummary,
}> {
  return payload
      ? sendWithPromise('browseokayNtpCreateSnapshot', kind, label, payload)
      : sendWithPromise('browseokayNtpCreateSnapshot', kind, label);
}

export function restoreBrowseokaySnapshot(snapshotId: string): Promise<{
  ok: boolean,
  error?: string,
  data?: {version: number, updated_at: string, payload: BrowseokaySyncPayload},
}> {
  return sendWithPromise('browseokayNtpRestoreSnapshot', snapshotId);
}

export function buildSyncPayload(state: BrowseokayNtpState): BrowseokaySyncPayload {
  const cfg = mergeBoConfig(state.config);
  // Strip device-local sync counters from payload so checksums match cleanly.
  const {
    lastSyncVersion: _v,
    lastSyncAt: _a,
    localModifiedAt: _m,
    wallpaperLastRotatedAt: _r,
    ...syncCfg
  } = cfg;
  let wallpaper = state.wallpaper;
  if (wallpaper?.type === 'local' &&
      ((wallpaper.url || '').length > 220000 || wallpaper.url?.startsWith('data:'))) {
    // Do not bloat cloud JSON with huge local upload data URIs.
    wallpaper = null;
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
    dailyLastDate: state.dailyLastDate || '',
    config: syncCfg,
    sites,
  };
}

function stableSiteKey(site: BrowseokaySite): string {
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
  const seen = new Set(localSites.map(stableSiteKey));
  const mergedSites = [...localSites];
  for (const item of cloudSites) {
    const key = stableSiteKey(item);
    if (key && !seen.has(key)) {
      seen.add(key);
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

export function repairBrowseokayState(state: BrowseokayNtpState): {
  patch: Record<string, unknown>,
  repairedSitesCount: number,
  removedDuplicates: number,
} {
  const cfg = mergeBoConfig(state.config);
  const rawSites = Array.isArray(state.sites) ? state.sites : [];
  const seen = new Set<string>();
  const cleanedSites: BrowseokaySite[] = [];
  let removedDuplicates = 0;

  for (const raw of rawSites) {
    if (!raw || typeof raw !== 'object' || !raw.url) {
      removedDuplicates++;
      continue;
    }
    const url = normalizeSiteUrl(raw.url);
    const key = url.toLowerCase().replace(/\/+$/, '');
    if (!key || seen.has(key)) {
      removedDuplicates++;
      continue;
    }
    seen.add(key);
    cleanedSites.push({
      ...raw,
      url,
      title: (raw.title || '').trim() || inferSiteTitleFromUrl(url) || '网站',
    });
  }

  const finalSites =
      cleanedSites.length > 0 ? cleanedSites : [...DEFAULT_BO_SITES];
  return {
    patch: {
      dim: Math.min(80, Math.max(0, state.dim ?? 18)),
      blur: Math.min(40, Math.max(0, state.blur ?? 0)),
      config: cfg,
      sites: finalSites,
    },
    repairedSitesCount: finalSites.length,
    removedDuplicates,
  };
}
