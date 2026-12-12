// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_desktop_page.html.js';
import type {BrowseokayNtpConfig, PageAnimation} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, LABEL_COLOR_PRESETS, LAYOUT_PRESETS, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';

export type DesktopSection =
    'layout' | 'icon' | 'font' | 'animation' | 'open-target';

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

  // Icon-dependent sections (layout/icon/font/animation/open site) are
  // disabled while all shortcuts are hidden.
  protected isShortcutsHidden_(): boolean {
    return !this.config.showShortcuts;
  }

  protected isSearchboxHidden_(): boolean {
    return !this.config.showSearchbox;
  }

  protected onShowShortcutsClick_() {
    this.savePatch_({showShortcuts: true});
  }

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
  }

  protected getLayoutPresetCards_(): LayoutPresetCard[] {
    const customRows = Math.min(8, Math.max(1, this.config.customRows || 3));
    const customCols = Math.min(12, Math.max(2, this.config.customCols || 7));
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
        label: p.isCustom ? `自定义(${customRows}×${customCols})` : p.label,
        cells,
      };
    });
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
    this.savePatch_({layoutId: id});
  }

  protected onRowsStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']);
    const next = Math.min(8, Math.max(1, (this.config.customRows || 3) + delta));
    this.savePatch_({layoutId: 'custom', customRows: next});
  }

  protected onColsStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']);
    const next = Math.min(12, Math.max(2, (this.config.customCols || 7) + delta));
    this.savePatch_({layoutId: 'custom', customCols: next});
  }

  protected onGridWidthInput_(e: Event) {
    this.savePatch_({gridWidthPct: Number((e.target as HTMLInputElement).value)});
  }

  protected onGridRowGapInput_(e: Event) {
    this.savePatch_({gridRowGap: Number((e.target as HTMLInputElement).value)});
  }

  protected onHideLabelClick_() {
    this.savePatch_({hideIconLabel: !this.config.hideIconLabel});
  }

  protected onIconShadowClick_() {
    this.savePatch_({iconShadow: this.config.iconShadow === false});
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

  protected onOpenSiteNewTabClick_() {
    this.savePatch_({openSiteNewTab: !this.config.openSiteNewTab});
  }

  protected onOpenSearchNewTabClick_() {
    this.savePatch_({openSearchNewTab: !this.config.openSearchNewTab});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-desktop-page': BrowseokayDesktopPageElement;
  }
}

customElements.define(
    BrowseokayDesktopPageElement.is, BrowseokayDesktopPageElement);
