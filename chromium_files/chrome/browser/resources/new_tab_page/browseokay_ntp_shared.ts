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

export interface BrowseokayWallpaperItem {
  id: string;
  collection?: string;
  type: 'image' | 'gradient' | 'local';
  title: string;
  credit?: string;
  tone?: 'dark' | 'light';
  url?: string;
  thumb_url?: string;
  css_background?: string;
}

export interface BrowseokayWallpaperCollection {
  id: string;
  name: string;
  cover_url?: string;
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

export const LAYOUT_PRESETS = [
  {id: '2x4', rows: 2, cols: 4, label: '2x4', isCustom: false},
  {id: '2x5', rows: 2, cols: 5, label: '2x5', isCustom: false},
  {id: '2x6', rows: 2, cols: 6, label: '2x6', isCustom: false},
  {id: '2x7', rows: 2, cols: 7, label: '2x7', isCustom: false},
  {id: '3x3', rows: 3, cols: 3, label: '3x3', isCustom: false},
  {id: 'custom', rows: 2, cols: 5, label: '自定义', isCustom: true},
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
  layoutId: '2x5',
  customRows: 2,
  customCols: 5,
  iconDensity: 'normal',
  iconStyle: 'original',
  iconRadius: 50,
  iconSize: 52,
  iconOpacity: 100,
  iconShadow: true,
  hideIconLabel: false,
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
    key: 'github',
    hosts: ['github.com'],
    title: 'GitHub',
    bg: '#24292f',
    fg: '#ffffff',
    darkFg: '#f4f4f5',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 2.2a9.8 9.8 0 0 0-3.1 19.1c.49.09.67-.21.67-.47v-1.7c-2.73.59-3.31-1.31-3.31-1.31-.45-1.13-1.09-1.43-1.09-1.43-.89-.61.07-.6.07-.6.98.07 1.5 1.01 1.5 1.01.87 1.5 2.29 1.07 2.85.82.09-.63.34-1.07.62-1.31-2.18-.25-4.47-1.09-4.47-4.85 0-1.07.38-1.95 1.01-2.64-.1-.25-.44-1.25.1-2.6 0 0 .82-.26 2.7 1.01a9.4 9.4 0 0 1 4.92 0c1.88-1.27 2.7-1.01 2.7-1.01.54 1.35.2 2.35.1 2.6.63.69 1.01 1.57 1.01 2.64 0 3.77-2.29 4.6-4.48 4.84.35.3.67.9.67 1.82v2.7c0 .26.18.56.68.47A9.8 9.8 0 0 0 12 2.2z"/></svg>`,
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
    key: 'vercel',
    hosts: ['vercel.com'],
    title: 'Vercel',
    bg: '#0a0a0c',
    fg: '#ffffff',
    darkFg: '#ffffff',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><polygon points="12 4.5 21 19.5 3 19.5"/></svg>`,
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
    key: 'cloudflare',
    hosts: ['dash.cloudflare.com', 'cloudflare.com'],
    title: 'Cloudflare',
    bg: 'linear-gradient(145deg, #fb923c 0%, #ea580c 100%)',
    fg: '#ffffff',
    darkFg: '#fb923c',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M6.4 17.6h11.3a3.3 3.3 0 0 0 .5-6.56A5.2 5.2 0 0 0 7.7 9.3a3.9 3.9 0 0 0-1.3 8.3z"/></svg>`,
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
    key: 'youtube',
    hosts: ['youtube.com', 'youtu.be'],
    title: 'YouTube',
    bg: 'linear-gradient(145deg, #ff2a2a 0%, #dc2626 100%)',
    fg: '#ffffff',
    darkFg: '#f87171',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M19.8 7.5a2.3 2.3 0 0 0-1.6-1.6C16.8 5.5 12 5.5 12 5.5s-4.8 0-6.2.4a2.3 2.3 0 0 0-1.6 1.6C3.8 8.9 3.8 12 3.8 12s0 3.1.4 4.5a2.3 2.3 0 0 0 1.6 1.6c1.4.4 6.2.4 6.2.4s4.8 0 6.2-.4a2.3 2.3 0 0 0 1.6-1.6c.4-1.4.4-4.5.4-4.5s0-3.1-.4-4.5zM10.4 14.8V9.2L15.2 12l-4.8 2.8z"/></svg>`,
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
    key: 'x',
    hosts: ['x.com', 'twitter.com'],
    title: 'X',
    bg: '#09090b',
    fg: '#ffffff',
    darkFg: '#ffffff',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M18.2 4h2.9l-6.3 7.2L22 20h-5.8l-4.5-5.9L6.5 20H3.6l6.7-7.7L3.4 4h6l4.1 5.4L18.2 4zm-1 14.4h1.6L8.9 5.5H7.2l10 12.9z"/></svg>`,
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
    key: 'zhihu',
    hosts: ['zhihu.com'],
    title: '知乎',
    bg: '#1772f6',
    fg: '#ffffff',
    darkFg: '#60a5fa',
    renderSvg: () => html`<svg viewBox="0 0 24 24" fill="currentColor"><path d="M5 7h6.5v1.8H9.2v2.7h2.7v1.8H9.2l-.3 1.2 2.8 3.2-1.4 1.3-2.1-2.5c-.6 1.2-1.4 2.2-2.4 3l-1.3-1.4c1.5-1.2 2.4-2.8 2.7-4.8H4.6v-1.8h2.8V8.8H5V7zm8.5.5H19v10.8h-5.5V7.5zm1.8 1.8v7.2h1.9V9.3h-1.9z"/></svg>`,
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
];

export const DEFAULT_BO_SITES: BrowseokaySite[] = [
  {title: 'Browseokay', url: 'https://browseokay.okayok.ai', brandKey: 'browseokay'},
  {title: 'GitHub', url: 'https://github.com', brandKey: 'github'},
  {title: 'DeepSeek', url: 'https://chat.deepseek.com', brandKey: 'deepseek'},
  {title: 'Vercel', url: 'https://vercel.com', brandKey: 'vercel'},
  {title: 'Figma', url: 'https://figma.com', brandKey: 'figma'},
  {title: 'Linear', url: 'https://linear.app', brandKey: 'linear'},
  {title: 'Cloudflare', url: 'https://dash.cloudflare.com', brandKey: 'cloudflare'},
  {title: 'Notion', url: 'https://notion.so', brandKey: 'notion'},
  {title: 'YouTube', url: 'https://youtube.com', brandKey: 'youtube'},
];

const KNOWN_SITE_TITLES: Record<string, string> = {
  'browseokay.okayok.ai': 'Browseokay',
  'qianwen.com': '通义千问',
  'tongyi.aliyun.com': '通义千问',
  'bilibili.com': '哔哩哔哩',
  'zhihu.com': '知乎',
  'juejin.cn': '掘金',
  'baidu.com': '百度',
  'taobao.com': '淘宝',
  'jd.com': '京东',
  'mail.qq.com': 'QQ邮箱',
  'youku.com': '优酷',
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
  return {
    ...DEFAULT_BO_CONFIG,
    ...(raw || {}),
  };
}

export function getLayoutDims(config: BrowseokayNtpConfig): {rows: number, cols: number} {
  if (config.layoutId === 'custom') {
    return {
      rows: Math.min(4, Math.max(1, config.customRows || 2)),
      cols: Math.min(8, Math.max(3, config.customCols || 5)),
    };
  }
  const found = LAYOUT_PRESETS.find(p => p.id === config.layoutId);
  return found ? {rows: found.rows, cols: found.cols} : {rows: 2, cols: 5};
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
    search_enabled?: boolean,
  },
}> {
  return sendWithPromise('browseokayNtpFetchCollections');
}

export function fetchBrowseokayDailyWallpaper(): Promise<{
  ok: boolean,
  error?: string,
  data?: {date?: string, item?: BrowseokayWallpaperItem},
}> {
  return sendWithPromise('browseokayNtpFetchDaily');
}

export function fetchBrowseokayRandomWallpaper(tone?: string): Promise<{
  ok: boolean,
  error?: string,
  data?: {item?: BrowseokayWallpaperItem},
}> {
  return tone
      ? sendWithPromise('browseokayNtpFetchRandom', tone)
      : sendWithPromise('browseokayNtpFetchRandom');
}

export function searchBrowseokayWallpapers(query: string): Promise<{
  ok: boolean,
  error?: string,
  data?: {items?: BrowseokayWallpaperItem[]},
}> {
  return sendWithPromise('browseokayNtpSearchWallpapers', query);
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
