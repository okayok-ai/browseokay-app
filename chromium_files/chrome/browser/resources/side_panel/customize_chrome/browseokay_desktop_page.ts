// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_desktop_page.html.js';
import type {BrowseokayNtpConfig, GridDensityPreset, PageAnimation} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, GRID_DENSITY_PRESETS, LABEL_COLOR_PRESETS, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';

export type DesktopSection =
    'layout' | 'icon' | 'font' | 'animation' | 'open-target';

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

  protected getDensityPresets_(): GridDensityPreset[] {
    return GRID_DENSITY_PRESETS;
  }

  protected getActiveDensityId_(): string {
    const match = GRID_DENSITY_PRESETS.find(
        p => p.iconSize === (this.config.iconSize || 72) &&
            p.gridColGap === (this.config.gridColGap ?? 36) &&
            p.gridRowGap === (this.config.gridRowGap ?? 36) &&
            p.gridWidthPct === (this.config.gridWidthPct || 84));
    return match ? match.id : '';
  }

  protected getLabelColorPresets_(): string[] {
    return LABEL_COLOR_PRESETS;
  }

  protected isCustomLabelColor_(): boolean {
    const cur = (this.config.labelColor || '').toLowerCase();
    return Boolean(cur) &&
        !LABEL_COLOR_PRESETS.some(c => c.toLowerCase() === cur);
  }

  private patchTimer_: number|null = null;
  private pendingPatch_: Partial<BrowseokayNtpConfig>|null = null;

  override disconnectedCallback() {
    super.disconnectedCallback();
    this.flushPendingPatch_();
  }

  private savePatch_(patch: Partial<BrowseokayNtpConfig>) {
    if (this.patchTimer_ !== null) {
      window.clearTimeout(this.patchTimer_);
      this.patchTimer_ = null;
    }
    this.pendingPatch_ = null;
    const next: BrowseokayNtpConfig = {
      ...this.config,
      ...patch,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  private savePatchThrottled_(patch: Partial<BrowseokayNtpConfig>) {
    const next: BrowseokayNtpConfig = {
      ...this.config,
      ...patch,
      localModifiedAt: Date.now(),
    };
    this.config = next;
    this.pendingPatch_ = {...(this.pendingPatch_ || {}), ...patch};
    if (this.patchTimer_ === null) {
      this.patchTimer_ = window.setTimeout(() => {
        this.flushPendingPatch_();
      }, 45);
    }
  }

  private flushPendingPatch_() {
    if (this.patchTimer_ !== null) {
      window.clearTimeout(this.patchTimer_);
      this.patchTimer_ = null;
    }
    if (!this.pendingPatch_) {
      return;
    }
    const next: BrowseokayNtpConfig = {
      ...this.config,
      ...this.pendingPatch_,
      localModifiedAt: Date.now(),
    };
    this.pendingPatch_ = null;
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onRangeChange_() {
    this.flushPendingPatch_();
  }

  protected onDensityPresetClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'];
    const preset = GRID_DENSITY_PRESETS.find(p => p.id === id);
    if (!preset) {
      return;
    }
    this.savePatch_({
      iconSize: preset.iconSize,
      gridColGap: preset.gridColGap,
      gridRowGap: preset.gridRowGap,
      gridWidthPct: preset.gridWidthPct,
    });
  }

  protected onGridWidthInput_(e: Event) {
    this.savePatchThrottled_(
        {gridWidthPct: Number((e.target as HTMLInputElement).value)});
  }

  protected onGridColGapInput_(e: Event) {
    this.savePatchThrottled_(
        {gridColGap: Number((e.target as HTMLInputElement).value)});
  }

  protected onGridRowGapInput_(e: Event) {
    this.savePatchThrottled_(
        {gridRowGap: Number((e.target as HTMLInputElement).value)});
  }

  protected onHideLabelClick_() {
    this.savePatch_({hideIconLabel: !this.config.hideIconLabel});
  }

  protected onIconShadowClick_() {
    this.savePatch_({iconShadow: this.config.iconShadow === false});
  }

  protected onIconRadiusInput_(e: Event) {
    this.savePatchThrottled_(
        {iconRadius: Number((e.target as HTMLInputElement).value)});
  }

  protected onIconOpacityInput_(e: Event) {
    this.savePatchThrottled_(
        {iconOpacity: Number((e.target as HTMLInputElement).value)});
  }

  protected onIconSizeInput_(e: Event) {
    this.savePatchThrottled_(
        {iconSize: Number((e.target as HTMLInputElement).value)});
  }

  protected onLabelSizeInput_(e: Event) {
    this.savePatchThrottled_(
        {labelSize: Number((e.target as HTMLInputElement).value)});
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
