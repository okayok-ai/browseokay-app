// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_desktop_page.html.js';
import type {BrowseokayNtpConfig, IconStyle, PageAnimation} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, getLayoutDims, LABEL_COLOR_PRESETS, LAYOUT_PRESETS, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';

export type DesktopSection =
    'layout' | 'icon' | 'font' | 'animation' | 'open-target';

interface IconPreviewSample {
  glyph: string;
  name: string;
  bg: string;
  fg: string;
}

interface LayoutPresetCard {
  id: string;
  rows: number;
  cols: number;
  label: string;
  isCustom: boolean;
  cells: Array<{alt: boolean}>;
}

export class BrowseokayDesktopPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-desktop-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      section: {type: String},
      config: {type: Object},
    };
  }

  accessor section: DesktopSection = 'layout';
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected onHeadingBackButtonClick_() {
    this.fire('back-click');
  }

  protected getSectionHeading_(): string {
    switch (this.section) {
      case 'layout':
        return '布局';
      case 'icon':
        return '图标';
      case 'font':
        return '字体';
      case 'animation':
        return '动画';
      case 'open-target':
        return '目标打开方式';
      default:
        return '桌面';
    }
  }

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
  }

  protected getLayoutPresetCards_(): LayoutPresetCard[] {
    const dims = getLayoutDims(this.config);
    return LAYOUT_PRESETS.map(p => {
      const cells: Array<{alt: boolean}> = [];
      if (!p.isCustom) {
        for (let r = 0; r < p.rows; r++) {
          for (let c = 0; c < p.cols; c++) {
            cells.push({alt: (r + c) % 2 === 1});
          }
        }
      }
      return {
        ...p,
        label: p.isCustom ? `自定义(${dims.rows}×${dims.cols})` : p.label,
        cells,
      };
    });
  }

  protected getPreviewSamples_(): IconPreviewSample[] {
    return [
      {glyph: 'G', name: 'Google', bg: '#ffffff', fg: '#1f1f1f'},
      {glyph: 'C', name: 'Claude', bg: '#d97757', fg: '#ffffff'},
      {glyph: 'G', name: 'GitHub', bg: '#24292f', fg: '#ffffff'},
    ];
  }

  protected previewTileStyle_(origBg: string, origFg: string): string {
    const iconSize = this.config.iconSize || 64;
    const scaledSize = Math.round(34 + ((iconSize - 44) / 40) * 14);
    const radius = this.config.iconRadius ?? 50;
    const opacity =
        (Math.min(100, Math.max(30, this.config.iconOpacity ?? 100)) / 100)
            .toFixed(2);
    let bg = origBg;
    let fg = origFg;
    if (this.config.iconStyle === 'dark') {
      bg = '#1c1c1e';
      fg = '#f4f4f5';
    } else if (this.config.iconStyle === 'tinted') {
      bg = 'var(--color-sys-tonal-container, #d3e3fd)';
      fg = 'var(--color-sys-on-tonal-container, #0b57d0)';
    }
    const shadow = this.config.iconShadow === false
        ? 'box-shadow:none;'
        : 'box-shadow:0 3px 10px rgba(0,0,0,0.14);';
    return `width:${scaledSize}px;height:${scaledSize}px;border-radius:${radius}%;opacity:${opacity};background:${bg};color:${fg};${shadow}`;
  }

  protected getLabelColorPresets_(): string[] {
    return LABEL_COLOR_PRESETS;
  }

  protected isCustomLabelColor_(): boolean {
    const cur = (this.config.labelColor || '').toLowerCase();
    return Boolean(cur) &&
        !LABEL_COLOR_PRESETS.some(c => c.toLowerCase() === cur);
  }

  private savePatch_(patch: Partial<BrowseokayNtpConfig>) {
    const next: BrowseokayNtpConfig = {
      ...this.config,
      ...patch,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onPresetClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'] || 'custom';
    if (id === 'custom' && this.config.layoutId !== 'custom') {
      const dims = getLayoutDims(this.config);
      this.savePatch_(
          {layoutId: id, customRows: dims.rows, customCols: dims.cols});
      return;
    }
    this.savePatch_({layoutId: id});
  }

  protected onRowsStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']);
    const next = Math.min(5, Math.max(1, (this.config.customRows || 3) + delta));
    this.savePatch_({layoutId: 'custom', customRows: next});
  }

  protected onColsStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']);
    const next = Math.min(9, Math.max(3, (this.config.customCols || 7) + delta));
    this.savePatch_({layoutId: 'custom', customCols: next});
  }

  protected onStyleClick_(e: Event) {
    const style = (e.currentTarget as HTMLElement).dataset['style'] as IconStyle;
    this.savePatch_({iconStyle: style});
  }

  protected onHideLabelChange_(e: Event) {
    this.savePatch_({hideIconLabel: (e.target as CrToggleElement).checked});
  }

  protected onIconShadowChange_(e: Event) {
    this.savePatch_({iconShadow: (e.target as CrToggleElement).checked});
  }

  protected onIconLaunchAnimChange_(e: Event) {
    this.savePatch_({iconLaunchAnim: (e.target as CrToggleElement).checked});
  }

  protected onIconRadiusInput_(e: Event) {
    this.savePatch_({iconRadius: Number((e.target as HTMLInputElement).value)});
  }

  protected onIconOpacityInput_(e: Event) {
    this.savePatch_({iconOpacity: Number((e.target as HTMLInputElement).value)});
  }

  protected onIconSizeInput_(e: Event) {
    this.savePatch_({iconSize: Number((e.target as HTMLInputElement).value)});
  }

  protected onLabelShadowChange_(e: Event) {
    this.savePatch_({labelShadow: (e.target as CrToggleElement).checked});
  }

  protected onLabelSizeInput_(e: Event) {
    this.savePatch_({labelSize: Number((e.target as HTMLInputElement).value)});
  }

  protected onLabelColorClick_(e: Event) {
    const color = (e.currentTarget as HTMLElement).dataset['color'] || '';
    this.savePatch_({labelColor: color});
  }

  protected onLabelColorPickerInput_(e: Event) {
    this.savePatch_({labelColor: (e.target as HTMLInputElement).value});
  }

  protected onPageAnimationClick_(e: Event) {
    const anim =
        (e.currentTarget as HTMLElement).dataset['anim'] as PageAnimation;
    this.savePatch_({pageAnimation: anim || 'slide'});
  }

  protected onOpenSiteNewTabChange_(e: Event) {
    this.savePatch_({openSiteNewTab: (e.target as CrToggleElement).checked});
  }

  protected onOpenSearchNewTabChange_(e: Event) {
    this.savePatch_({openSearchNewTab: (e.target as CrToggleElement).checked});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-desktop-page': BrowseokayDesktopPageElement;
  }
}

customElements.define(
    BrowseokayDesktopPageElement.is, BrowseokayDesktopPageElement);
