// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_icons_page.html.js';
import type {BrowseokayNtpConfig, IconStyle} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';

interface IconPreviewSample {
  glyph: string;
  name: string;
  bg: string;
  fg: string;
}

export class BrowseokayIconsPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-icons-page';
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

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
  }

  protected getPreviewSamples_(): IconPreviewSample[] {
    return [
      {glyph: 'B', name: 'Browse', bg: '#18181b', fg: '#fafafa'},
      {glyph: 'G', name: 'GitHub', bg: '#24292f', fg: '#ffffff'},
      {glyph: 'N', name: 'Notion', bg: '#ffffff', fg: '#18181b'},
    ];
  }

  protected previewTileStyle_(origBg: string, origFg: string): string {
    const scaledSize = Math.round(
        34 + ((Math.min(68, Math.max(40, this.config.iconSize)) - 40) / 28) * 14);
    const radius = this.config.iconRadius;
    const opacity = (this.config.iconOpacity / 100).toFixed(2);
    let bg = origBg;
    let fg = origFg;
    if (this.config.iconStyle === 'dark') {
      bg = '#27272a';
      fg = '#f4f4f5';
    } else if (this.config.iconStyle === 'tinted') {
      bg = 'var(--color-sys-tonal-container, rgba(11, 87, 208, 0.16))';
      fg = 'var(--color-sys-on-tonal-container, #0b57d0)';
    }
    return `width:${scaledSize}px;height:${scaledSize}px;border-radius:${radius}%;opacity:${opacity};background:${bg};color:${fg};`;
  }

  private savePatch_(patch: Partial<BrowseokayNtpConfig>) {
    const next = {...this.config, ...patch};
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onShapeClick_(e: Event) {
    const radius = Number((e.currentTarget as HTMLElement).dataset['radius']);
    this.savePatch_({iconRadius: radius});
  }

  protected onStyleClick_(e: Event) {
    const style = (e.currentTarget as HTMLElement).dataset['style'] as IconStyle;
    this.savePatch_({iconStyle: style});
  }

  protected onRadiusInput_(e: Event) {
    this.savePatch_({iconRadius: Number((e.target as HTMLInputElement).value)});
  }

  protected onSizeInput_(e: Event) {
    this.savePatch_({iconSize: Number((e.target as HTMLInputElement).value)});
  }

  protected onOpacityInput_(e: Event) {
    this.savePatch_({iconOpacity: Number((e.target as HTMLInputElement).value)});
  }

  protected onShadowChange_(e: Event) {
    this.savePatch_({iconShadow: (e.target as CrToggleElement).checked});
  }

  protected onHideLabelChange_(e: Event) {
    this.savePatch_({hideIconLabel: (e.target as CrToggleElement).checked});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-icons-page': BrowseokayIconsPageElement;
  }
}

customElements.define(BrowseokayIconsPageElement.is, BrowseokayIconsPageElement);
