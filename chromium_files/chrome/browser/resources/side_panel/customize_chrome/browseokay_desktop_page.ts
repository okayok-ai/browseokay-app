// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_desktop_page.html.js';
import type {BrowseokayNtpConfig, IconSizePreset, IconStyle} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, getLayoutDims, LAYOUT_PRESETS, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';

interface IconPreviewSample {
  glyph: string;
  name: string;
  bg: string;
  fg: string;
}

const ICON_SIZE_MAP: Record<IconSizePreset, number> = {
  small: 52,
  medium: 64,
  large: 76,
};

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
      config: {type: Object},
    };
  }

  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected onHeadingBackButtonClick_() {
    this.fire('back-click');
  }

  protected getLayoutPresets_() {
    return LAYOUT_PRESETS;
  }

  protected getSizePreset_(): IconSizePreset {
    if (this.config.iconSize <= 56) {
      return 'small';
    }
    if (this.config.iconSize >= 70) {
      return 'large';
    }
    return 'medium';
  }

  protected getShapeBucket_(): 'circle'|'rounded'|'square' {
    if (this.config.iconRadius >= 40) {
      return 'circle';
    }
    if (this.config.iconRadius >= 20) {
      return 'rounded';
    }
    return 'square';
  }

  protected getPreviewSamples_(): IconPreviewSample[] {
    return [
      {glyph: 'G', name: 'Google', bg: '#ffffff', fg: '#1f1f1f'},
      {glyph: 'C', name: 'Claude', bg: '#d97757', fg: '#ffffff'},
      {glyph: 'G', name: 'GitHub', bg: '#24292f', fg: '#ffffff'},
    ];
  }

  protected previewTileStyle_(origBg: string, origFg: string): string {
    const preset = this.getSizePreset_();
    const scaledSize = preset === 'small' ? 36 : (preset === 'large' ? 48 : 42);
    const shape = this.getShapeBucket_();
    const radius = shape === 'circle' ? 50 : (shape === 'rounded' ? 26 : 14);
    let bg = origBg;
    let fg = origFg;
    if (this.config.iconStyle === 'dark') {
      bg = '#1c1c1e';
      fg = '#f4f4f5';
    } else if (this.config.iconStyle === 'tinted') {
      bg = 'var(--color-sys-tonal-container, #d3e3fd)';
      fg = 'var(--color-sys-on-tonal-container, #0b57d0)';
    }
    return `width:${scaledSize}px;height:${scaledSize}px;border-radius:${radius}%;background:${bg};color:${fg};`;
  }

  private savePatch_(patch: Partial<BrowseokayNtpConfig>) {
    const next = {...this.config, ...patch};
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onShowShortcutsChange_(e: Event) {
    this.savePatch_({showShortcuts: (e.target as CrToggleElement).checked});
  }

  protected onOpenNewTabChange_(e: Event) {
    this.savePatch_({openSiteNewTab: (e.target as CrToggleElement).checked});
  }

  protected onHideLabelChange_(e: Event) {
    this.savePatch_({hideIconLabel: (e.target as CrToggleElement).checked});
  }

  protected onPresetClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'] || '3x7';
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
    const next = Math.min(4, Math.max(1, (this.config.customRows || 3) + delta));
    this.savePatch_({layoutId: 'custom', customRows: next});
  }

  protected onColsStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']);
    const next = Math.min(8, Math.max(3, (this.config.customCols || 7) + delta));
    this.savePatch_({layoutId: 'custom', customCols: next});
  }

  protected onSizePresetClick_(e: Event) {
    const preset =
        (e.currentTarget as HTMLElement).dataset['preset'] as IconSizePreset;
    const iconSize = ICON_SIZE_MAP[preset] || 64;
    this.savePatch_({iconSize});
  }

  protected onStyleClick_(e: Event) {
    const style = (e.currentTarget as HTMLElement).dataset['style'] as IconStyle;
    this.savePatch_({iconStyle: style});
  }

  protected onShapeClick_(e: Event) {
    const radius = Number((e.currentTarget as HTMLElement).dataset['radius']);
    this.savePatch_({iconRadius: radius});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-desktop-page': BrowseokayDesktopPageElement;
  }
}

customElements.define(
    BrowseokayDesktopPageElement.is, BrowseokayDesktopPageElement);
