// Copyright 2026 Okayok AI

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import {SOLID_ICON_COLORS} from './browseokay_ntp_shared.js';
import type {BrowseokaySiteEditorPageElement} from './browseokay_site_editor_page.js';

export function getHtml(this: BrowseokaySiteEditorPageElement) {
  return html`<!--_html_template_start_-->
<div class="bo-header">
  <sp-heading @back-button-click="${this.onHeadingBackButtonClick_}"
      back-button-aria-label="$i18n{backButton}">
    <h2 slot="heading">${this.isEditingExisting_() ? '编辑图标' : '添加图标'}</h2>
  </sp-heading>
</div>

<div class="bo-scroll">

  <form @submit="${this.onFormSubmit_}">
    <div class="edit-field">
      <label class="edit-label" for="editUrlInput">网站地址</label>
      <input id="editUrlInput" class="edit-input" type="text"
          placeholder="https://example.com"
          .value="${this.urlValue_}"
          @input="${this.onUrlInput_}"
          @blur="${this.onUrlBlur_}">
      ${this.urlError_ ? html`
        <div class="edit-error">${this.urlError_}</div>
      ` : ''}
    </div>

    <div class="edit-field">
      <label class="edit-label" for="editTitleInput">网站名称</label>
      <input id="editTitleInput" class="edit-input" type="text"
          placeholder="例如 GitHub"
          .value="${this.titleValue_}"
          @input="${this.onTitleInput_}">
    </div>

    <div class="edit-label">选择图标</div>
    <div class="choice-grid">
      <button type="button"
          class="choice-btn ${this.iconMode_ === 'default' ? 'active' : ''}"
          data-mode="default" @click="${this.onModeClick_}">
        <div class="choice-box" style="${this.getPreviewSimpleBoxStyle_()}">
          ${this.getPreviewPreset_() ? html`
            <div class="choice-svg">${this.getPreviewPreset_()!.renderSvg()}</div>
          ` : html`
            ${this.getPreviewSimpleSvgUrl_() ? html`
              <img class="choice-favicon" src="${this.getPreviewSimpleSvgUrl_()}"
                  @error="${this.onSimpleError_}">
            ` : html`
              <span>${this.getGlyphText_().slice(0, 1).toUpperCase()}</span>
            `}
          `}
        </div>
        <span>Simple 图标</span>
      </button>

      <button type="button"
          class="choice-btn ${this.iconMode_ === 'lobe' ? 'active' : ''}"
          data-mode="lobe" @click="${this.onModeClick_}">
        <div class="choice-box" style="${this.getPreviewLobeBoxStyle_()}">
          ${this.getPreviewLobeSvgUrl_() ? html`
            <img class="choice-lobe-img" src="${this.getPreviewLobeSvgUrl_()}"
                @error="${this.onLobeError_}">
          ` : html`
            <span>${this.getGlyphText_().slice(0, 1).toUpperCase()}</span>
          `}
        </div>
        <span>Lobe 图标</span>
      </button>

      <button type="button"
          class="choice-btn ${this.iconMode_ === 'favicon' ? 'active' : ''}"
          data-mode="favicon" @click="${this.onModeClick_}">
        <div class="choice-box" style="${this.getPreviewSiteFaviconBoxStyle_()}">
          ${this.getPreviewSiteFaviconUrl_() ? html`
            <img class="choice-favicon" src="${this.getPreviewSiteFaviconUrl_()}"
                @error="${this.onFaviconError_}">
          ` : html`
            <span>${this.getGlyphText_().slice(0, 1).toUpperCase()}</span>
          `}
        </div>
        <span>网站 Logo</span>
      </button>

      <button type="button"
          class="choice-btn ${this.iconMode_ === 'mono' ? 'active' : ''}"
          data-mode="mono" @click="${this.onModeClick_}">
        <div class="choice-box mono-box">${this.getGlyphText_().slice(0, 1).toUpperCase()}</div>
        <span>极简徽标</span>
      </button>

      <button type="button"
          class="choice-btn ${this.iconMode_ === 'solid' ? 'active' : ''}"
          data-mode="solid" @click="${this.onModeClick_}">
        <div class="choice-box"
            style="background:${this.solidColor_};color:#fff;font-size:${this.getPreviewSolidFontSize_()}px;">
          ${this.getGlyphText_()}
        </div>
        <span>纯色图标</span>
      </button>

      <button type="button"
          class="choice-btn ${this.iconMode_ === 'custom' ? 'active' : ''}"
          @click="${this.onCustomChoiceClick_}">
        <div class="choice-box upload-box">
          ${this.getCustomIconSrc_() ? html`
            <img class="choice-custom-img" src="${this.getCustomIconSrc_()}">
          ` : html`+`}
        </div>
        <span>本地图标</span>
      </button>
      <input id="localIconInput" type="file" accept="image/*" hidden
          @change="${this.onLocalIconChange_}">
    </div>

    ${this.iconMode_ === 'custom' ? html`
      <div class="replace-icon-row">
        <button type="button" class="replace-icon-btn"
            @click="${this.onUploadClick_}">更换本地图片</button>
      </div>
    ` : ''}

    ${this.iconMode_ === 'solid' ? html`
      <div class="solid-config-box">
        <div class="edit-field">
          <label class="edit-label" for="iconTextInput">图标文字</label>
          <input id="iconTextInput" class="edit-input" type="text"
              maxlength="4" placeholder="最多 4 个字"
              .value="${this.iconText_}"
              @input="${this.onIconTextInput_}">
        </div>
        <div class="bo-slider-item">
          <div class="bo-slider-head">
            <span class="bo-slider-title">字体大小</span>
            <span class="bo-slider-val">${this.iconFontSize_}px</span>
          </div>
          <input class="bo-range" type="range" min="14" max="32" step="1"
              title="双击恢复默认值"
              style="${this.rangeStyle_(this.iconFontSize_, 14, 32)}"
              .value="${String(this.iconFontSize_)}"
              @dblclick="${this.onFontSizeDblclick_}"
              @input="${this.onFontSizeInput_}">
        </div>
        <div class="edit-label bo-section-spaced">颜色</div>
        <div class="color-dot-row">
          ${SOLID_ICON_COLORS.map(item => html`
            <button type="button"
                class="color-dot ${this.solidColor_ === item ? 'selected' : ''}"
                style="background:${item};"
                data-color="${item}"
                @click="${this.onColorClick_}"></button>
          `)}
          <label class="color-dot rainbow" title="自定义颜色">
            <input type="color" .value="${this.solidColor_}"
                @input="${this.onColorPickerInput_}">
          </label>
        </div>
      </div>
    ` : ''}

    <div class="actions-stack">
      <button type="submit" class="confirm-btn"
          ?disabled="${!this.canSubmit_()}">确定</button>
      <button type="button" class="cancel-btn"
          @click="${this.onHeadingBackButtonClick_}">取消</button>
      ${this.isEditingExisting_() ? html`
        <button type="button" class="delete-btn"
            @click="${this.onDeleteClick_}">删除网站</button>
      ` : ''}
    </div>
  </form>

${!this.isEditingExisting_() && this.getRecommendedSites_().length > 0 ? html`
    <hr class="bo-divider">
    <div class="bo-group-title">常用网站推荐</div>
    <div class="rec-sites-grid">
      ${this.getRecommendedSites_().map(item => html`
        <button type="button" class="rec-site-chip"
            data-url="${item.url}"
            @click="${this.onRecommendedClick_}">
          <span class="rec-site-icon"
              style="${this.getRecommendedBadgeStyle_(item)}">
            ${this.renderRecommendedPresetSvg_(item) ? html`
              ${this.renderRecommendedPresetSvg_(item)}
            ` : html`
              <img class="rec-site-favicon"
                  src="${this.getRecommendedFavicon_(item)}" alt="">
            `}
          </span>
          <span class="rec-site-title">${item.title}</span>
          <span class="rec-site-plus">+</span>
        </button>
      `)}
    </div>
` : ''}
</div>
<!--_html_template_end_-->`;
}
