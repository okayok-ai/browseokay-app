// Copyright 2026 Okayok AI

import 'chrome://customize-chrome-side-panel.top-chrome/shared/sp_heading.js';
import '/strings.m.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {BrowseokayAccountStatus, BrowseokayNtpConfig} from './browseokay_ntp_shared.js';
import {DEFAULT_BO_CONFIG, getBrowseokayAccountStatus, listenBrowseokayAccountStatus, saveBrowseokayNtpState, startBrowseokaySignIn, toWebUiImageUrl} from './browseokay_ntp_shared.js';
import {getCss} from './browseokay_subpage_shared.css.js';
import {getHtml} from './browseokay_sync_page.html.js';

export class BrowseokaySyncPageElement extends CrLitElement {
  static get is() {
    return 'browseokay-sync-page';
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
      account_: {type: Object},
      avatarFailed_: {type: Boolean},
    };
  }

  accessor config: BrowseokayNtpConfig = DEFAULT_BO_CONFIG;

  protected accessor account_: BrowseokayAccountStatus = {signedIn: false};
  private accessor avatarFailed_: boolean = false;
  private stopAccountListen_: (() => void)|null = null;

  override connectedCallback() {
    super.connectedCallback();
    void this.refreshAccount_();
    this.stopAccountListen_ = listenBrowseokayAccountStatus(acct => {
      this.avatarFailed_ = false;
      this.account_ = acct || {signedIn: false};
    });
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    this.stopAccountListen_?.();
    this.stopAccountListen_ = null;
  }

  resetSubView() {
    // Kept for Customize Chrome side panel page transition hooks.
  }

  focusOnBackButton() {
    this.shadowRoot.querySelector('sp-heading')?.focus();
  }

  protected onHeadingBackButtonClick_() {
    this.fire('back-click');
  }

  protected formatSyncTime_(isoOrEmpty?: string): string {
    if (!isoOrEmpty) {
      return '尚未同步';
    }
    const d = new Date(isoOrEmpty);
    if (Number.isNaN(d.getTime())) {
      return '尚未同步';
    }
    const y = d.getFullYear();
    const m = d.getMonth() + 1;
    const day = d.getDate();
    const hh = String(d.getHours()).padStart(2, '0');
    const mm = String(d.getMinutes()).padStart(2, '0');
    return `${y}年${m}月${day}日 ${hh}:${mm}`;
  }

  private async refreshAccount_() {
    try {
      this.avatarFailed_ = false;
      const acct = await getBrowseokayAccountStatus();
      this.account_ = acct || {signedIn: false};
    } catch {
      this.account_ = {signedIn: false};
    }
  }

  protected getAccountAvatarSrc_(): string {
    if (this.avatarFailed_) {
      return '';
    }
    if (this.account_.avatarData) {
      return this.account_.avatarData;
    }
    return toWebUiImageUrl(this.account_.avatarUrl);
  }

  protected getAccountInitial_(): string {
    const label = (this.account_.name || this.account_.email || 'B').trim();
    return label.slice(0, 1).toUpperCase();
  }

  protected onAvatarError_() {
    this.avatarFailed_ = true;
  }

  protected onSignInClick_() {
    void startBrowseokaySignIn();
  }

  protected onCloudSyncToggleClick_() {
    const next: BrowseokayNtpConfig = {
      ...this.config,
      cloudSyncEnabled: !this.config.cloudSyncEnabled,
    };
    this.config = next;
    void saveBrowseokayNtpState({config: next});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'browseokay-sync-page': BrowseokaySyncPageElement;
  }
}

customElements.define(BrowseokaySyncPageElement.is, BrowseokaySyncPageElement);
