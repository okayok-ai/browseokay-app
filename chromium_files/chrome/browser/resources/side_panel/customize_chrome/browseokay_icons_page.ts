// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '/strings.m.js';

import type {CrToggleElement} from 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_icons_page.html.js';
import type {BrowseokayNtpConfig, IconStyle} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, saveBrowseokayNtpState} from './browseokay_ntp_shared.js';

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
