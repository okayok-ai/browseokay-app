// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_layout_page.html.js';
import type {BrowseokayNtpConfig, IconDensity, ShortcutMode} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, getLayoutDims, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {browserProxyFactory} from './customize_chrome.mojom-webui.js';
import {TileType} from './tile_type.mojom-webui.js';

export class BrowseokayLayoutPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-layout-page';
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

  private savePatch_(patch: Partial<BrowseokayNtpConfig>) {
    const next = {...this.config, ...patch};
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }

  protected onShowShortcutsChange_(e: Event) {
    const checked = (e.target as CrToggleElement).checked;
    this.savePatch_({showShortcuts: checked});
    if (this.config.shortcutMode === 'top') {
      browserProxyFactory.getInstance().handler.setMostVisitedSettings(
          [TileType.kTopSites], checked, checked);
    }
  }

  protected onShortcutModeClick_(e: Event) {
    const mode =
        (e.currentTarget as HTMLElement).dataset['mode'] as ShortcutMode;
    this.savePatch_({shortcutMode: mode});
    if (mode === 'top') {
      browserProxyFactory.getInstance().handler.setMostVisitedSettings(
          [TileType.kTopSites], this.config.showShortcuts,
          this.config.showShortcuts);
    }
  }

  protected onOpenNewTabChange_(e: Event) {
    this.savePatch_({openSiteNewTab: (e.target as CrToggleElement).checked});
  }

  protected onPresetClick_(e: Event) {
    const id = (e.currentTarget as HTMLElement).dataset['id'] || '2x5';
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
    const next = Math.min(4, Math.max(1, (this.config.customRows || 2) + delta));
    this.savePatch_({layoutId: 'custom', customRows: next});
  }

  protected onColsStepClick_(e: Event) {
    const delta = Number((e.currentTarget as HTMLElement).dataset['delta']);
    const next = Math.min(8, Math.max(3, (this.config.customCols || 5) + delta));
    this.savePatch_({layoutId: 'custom', customCols: next});
  }

  protected onDensityClick_(e: Event) {
    const density =
        (e.currentTarget as HTMLElement).dataset['density'] as IconDensity;
    this.savePatch_({iconDensity: density});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-layout-page': BrowseokayLayoutPageElement;
  }
}

customElements.define(
    BrowseokayLayoutPageElement.is, BrowseokayLayoutPageElement);
