// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getHtml} from './browseokay_elements_page.html.js';
import type {BrowseokayNtpConfig, SearchEngineId, SearchEngineInfo} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, saveBrowseokayNtpState, SEARCH_ENGINES} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {browserProxyFactory} from './customize_chrome.mojom-webui.js';

export type ElementsSection = 'search' | 'view';

export class BrowseokayElementsPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-elements-page';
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
      modulesEnabled: {type: Boolean},
      hasWallpaper: {type: Boolean},
    };
  }

  accessor section: ElementsSection = 'search';
  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;
  accessor modulesEnabled: boolean = false;
  accessor hasWallpaper: boolean = false;

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected onHeadingBackButtonClick_() {
    this.fire('back-click');
  }

  protected getHeading_(): string {
    return this.section === 'view' ? '视图' : '搜索框';
  }

  protected rangeStyle_(value: number, min: number, max: number): string {
    const pct = Math.max(0, Math.min(100, ((value - min) / (max - min)) * 100));
    return `--range-pct: ${pct.toFixed(1)}%`;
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

  protected getSearchEngines_(): SearchEngineInfo[] {
    return SEARCH_ENGINES;
  }

  protected isEngineSelected_(id: SearchEngineId): boolean {
    return (this.config.searchEngine || 'default') === id;
  }

  protected onSearchEngineClick_(e: Event) {
    const id =
        (e.currentTarget as HTMLElement).dataset['engine'] as SearchEngineId;
    if (!id) {
      return;
    }
    // Only affects the Browseokay NTP search box; Chrome's default search
    // provider is never touched (a non-Google default would replace the NTP).
    this.savePatch_({searchEngine: id});
  }

  protected onShowHeaderChange_(e: Event) {
    const checked = (e.target as CrToggleElement).checked;
    // Keep the legacy headerMode in sync for older clients reading it.
    this.savePatch_({
      showHeader: checked,
      headerMode: checked ? 'clock' : 'hidden',
    });
  }

  protected onShowCornerButtonChange_(e: Event) {
    this.savePatch_({showCornerButton: (e.target as CrToggleElement).checked});
  }

  protected onDesktopZoomInput_(e: Event) {
    this.savePatch_(
        {desktopZoom: Number((e.target as HTMLInputElement).value)});
  }

  protected onShowRandomFabChange_(e: Event) {
    this.savePatch_({showRandomFab: (e.target as CrToggleElement).checked});
  }

  protected onShowPageArrowsChange_(e: Event) {
    this.savePatch_({showPageArrows: (e.target as CrToggleElement).checked});
  }

  protected onHideShortcutsChange_(e: Event) {
    this.savePatch_({showShortcuts: !(e.target as CrToggleElement).checked});
  }

  protected onShowCardsChange_(e: Event) {
    const checked = (e.target as CrToggleElement).checked;
    this.savePatch_({showCards: checked});
    if (this.modulesEnabled) {
      browserProxyFactory.getInstance().handler.setModulesVisible(checked);
    }
  }

  protected onHideSearchboxChange_(e: Event) {
    this.savePatch_({showSearchbox: !(e.target as CrToggleElement).checked});
  }

  protected onKeepSearchTextChange_(e: Event) {
    this.savePatch_({keepSearchText: (e.target as CrToggleElement).checked});
  }

  protected onHideSearchButtonsChange_(e: Event) {
    this.savePatch_({hideSearchButtons: (e.target as CrToggleElement).checked});
  }

  protected onSearchSizeInput_(e: Event) {
    this.savePatch_({searchSize: Number((e.target as HTMLInputElement).value)});
  }

  protected onSearchRadiusInput_(e: Event) {
    this.savePatch_(
        {searchRadius: Number((e.target as HTMLInputElement).value)});
  }

  protected onSearchOpacityInput_(e: Event) {
    this.savePatch_(
        {searchOpacity: Number((e.target as HTMLInputElement).value)});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-elements-page': BrowseokayElementsPageElement;
  }
}

customElements.define(
    BrowseokayElementsPageElement.is, BrowseokayElementsPageElement);
