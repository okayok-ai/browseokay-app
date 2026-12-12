// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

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

  protected onShowHeaderClick_() {
    const next = !this.config.showHeader;
    // Keep the legacy headerMode in sync for older clients reading it.
    this.savePatch_({
      showHeader: next,
      headerMode: next ? 'clock' : 'hidden',
    });
  }

  protected onShowCornerButtonClick_() {
    this.savePatch_({showCornerButton: !this.config.showCornerButton});
  }

  protected onShowRandomFabClick_() {
    this.savePatch_({showRandomFab: !this.config.showRandomFab});
  }

  protected onShowPageArrowsClick_() {
    this.savePatch_({showPageArrows: !this.config.showPageArrows});
  }

  protected onHideShortcutsClick_() {
    this.savePatch_({showShortcuts: !this.config.showShortcuts});
  }

  protected onShowCardsClick_() {
    const next = !this.config.showCards;
    this.savePatch_({showCards: next});
    if (this.modulesEnabled) {
      browserProxyFactory.getInstance().handler.setModulesVisible(next);
    }
  }

  protected onHideSearchboxClick_() {
    this.savePatch_({showSearchbox: !this.config.showSearchbox});
  }

  protected onKeepSearchTextClick_() {
    this.savePatch_({keepSearchText: !this.config.keepSearchText});
  }

  protected onHideSearchButtonsClick_() {
    this.savePatch_({hideSearchButtons: !this.config.hideSearchButtons});
  }

  protected onRangeDblclick_(e: Event) {
    e.preventDefault();
    const input = e.currentTarget as HTMLInputElement;
    const field = input.dataset['field'] as
        'searchSize' | 'searchRadius' | 'searchOpacity' | undefined;
    if (!field) {
      return;
    }
    const defaultVal = DEFAULT_BO_CONFIG[field];
    input.value = String(defaultVal);
    this.savePatch_({[field]: defaultVal});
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
