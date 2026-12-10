// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/totp_autofill_helper.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"
#include "chrome/browser/infobars/confirm_infobar_creator.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/infobars/core/confirm_infobar_delegate.h"
#include "components/infobars/core/infobar.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"

namespace browseokay::totp {
namespace {

constexpr char16_t kProbeOtpInputsJs[] = uR"JS(
(() => {
  const isVisible = (el) => {
    if (!el || el.disabled || el.readOnly) return false;
    const style = window.getComputedStyle(el);
    if (!style || style.display === 'none' || style.visibility === 'hidden') return false;
    return el.getClientRects().length > 0;
  };
  const inputs = Array.from(document.querySelectorAll('input')).filter(isVisible);
  const singleMatch = inputs.some((el) => {
    if (el.maxLength === 1) return false;
    const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
    const meta = ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '')).toLowerCase();
    return ac === 'one-time-code' ||
           /(?:^|[^a-z])(otp|totp|2fa|digits|authcode|mfa)(?:$|[^a-z])/.test(meta);
  });
  const splitBoxes = inputs.filter((el) => el.maxLength === 1);
  return Boolean(singleMatch || splitBoxes.length >= 6);
})()
)JS";

class BrowseokayTotpInfoBarDelegate : public ConfirmInfoBarDelegate {
 public:
  BrowseokayTotpInfoBarDelegate(
      base::WeakPtr<content::WebContents> web_contents,
      std::string entry_id,
      std::string issuer)
      : web_contents_(std::move(web_contents)),
        entry_id_(std::move(entry_id)),
        issuer_(std::move(issuer)) {}

  ~BrowseokayTotpInfoBarDelegate() override = default;

  infobars::InfoBarDelegate::InfoBarIdentifier GetIdentifier() const override {
    return static_cast<infobars::InfoBarDelegate::InfoBarIdentifier>(141);
  }

  const gfx::VectorIcon& GetVectorIcon() const override {
    return vector_icons::kPasskeyIcon;
  }

  std::u16string GetMessageText() const override {
    std::string label =
        issuer_.empty()
            ? "Browseokay 2FA 验证器：检测到验证码输入框，点击验证并填入实时动态码"
            : ("Browseokay 2FA 验证器：检测到 " + issuer_ +
               " 验证码输入框，点击验证并填入动态码");
    return base::UTF8ToUTF16(label);
  }

  int GetButtons() const override { return BUTTON_OK; }

  std::u16string GetButtonLabel(InfoBarButton button) const override {
    if (button == BUTTON_OK) {
      return u"验证并填入 2FA 验证码";
    }
    return ConfirmInfoBarDelegate::GetButtonLabel(button);
  }

  bool Accept() override {
    if (!web_contents_) {
      return true;
    }
    Profile* profile =
        Profile::FromBrowserContext(web_contents_->GetBrowserContext());
    if (!profile) {
      return true;
    }
    BrowseokayTotpService::GetInstance()->GenerateCodeForAutofill(
        profile, entry_id_,
        base::BindOnce(
            [](base::WeakPtr<content::WebContents> wc, std::string code,
               std::string /*error*/) {
              if (!wc || code.empty()) {
                return;
              }
              if (content::RenderFrameHost* rfh = wc->GetFocusedFrame()) {
                FillOtpInRenderFrame(rfh, code);
              } else if (content::RenderFrameHost* main_rfh =
                             wc->GetPrimaryMainFrame()) {
                FillOtpInRenderFrame(main_rfh, code);
              }
            },
            web_contents_));
    return true;
  }

 private:
  base::WeakPtr<content::WebContents> web_contents_;
  std::string entry_id_;
  std::string issuer_;
};

}  // namespace

void FillOtpInRenderFrame(content::RenderFrameHost* rfh,
                          const std::string& code) {
  FillOtpInRenderFrameWithResult(rfh, code, base::NullCallback());
}

void FillOtpInRenderFrameWithResult(
    content::RenderFrameHost* rfh,
    const std::string& code,
    base::OnceCallback<void(bool filled, std::string kind)> done) {
  if (!rfh || code.empty()) {
    if (done) {
      std::move(done).Run(false, "none");
    }
    return;
  }
  std::optional<std::string> code_json = base::WriteJson(base::Value(code));
  if (!code_json) {
    if (done) {
      std::move(done).Run(false, "none");
    }
    return;
  }

  std::string script = base::StrCat({
      R"JS((function(code) {
        const setter = Object.getOwnPropertyDescriptor(
            window.HTMLInputElement.prototype, 'value')?.set;
        const setVal = (el, v) => {
          if (!el) return;
          el.focus();
          if (setter) setter.call(el, v);
          else el.value = v;
          el.dispatchEvent(new Event('input', { bubbles: true }));
          el.dispatchEvent(new Event('change', { bubbles: true }));
        };
        const isVisible = (el) => {
          if (!el || el.disabled || el.readOnly) return false;
          const st = window.getComputedStyle(el);
          if (!st || st.display === 'none' || st.visibility === 'hidden') return false;
          return el.getClientRects().length > 0;
        };
        const inputs = Array.from(document.querySelectorAll('input')).filter(isVisible);
        const splitBoxes = inputs.filter((el) => el.maxLength === 1);
        if (splitBoxes.length >= code.length) {
          for (let i = 0; i < code.length; i++) {
            setVal(splitBoxes[i], code[i]);
          }
          return { filled: true, kind: 'split' };
        }
        const singleMatch = inputs.find((el) => {
          if (el.maxLength === 1) return false;
          const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
          const aria = (el.getAttribute('aria-label') || '').toLowerCase();
          const meta = ((el.name || '') + ' ' + (el.id || '') + ' ' +
                        (el.placeholder || '') + ' ' + aria).toLowerCase();
          return ac === 'one-time-code' ||
                 /(?:^|[^a-z])(otp|totp|2fa|digits|authcode|mfa|verification|passcode|app_otp)(?:$|[^a-z])/.test(meta);
        });
        if (singleMatch) {
          setVal(singleMatch, code);
          return { filled: true, kind: 'single' };
        }
        if (document.activeElement &&
            document.activeElement.tagName === 'INPUT' &&
            isVisible(document.activeElement)) {
          setVal(document.activeElement, code);
          return { filled: true, kind: 'focused' };
        }
        return { filled: false, kind: 'none' };
      }))JS",
      "(", *code_json, ");"});

  auto callback = done ? base::BindOnce(
                             [](base::OnceCallback<void(bool, std::string)> cb,
                                base::Value val) {
                               bool filled = false;
                               std::string kind = "none";
                               if (val.is_dict()) {
                                 filled = val.GetDict().FindBool("filled").value_or(false);
                                 if (const std::string* k = val.GetDict().FindString("kind")) {
                                   kind = *k;
                                 }
                               }
                               std::move(cb).Run(filled, std::move(kind));
                             },
                             std::move(done))
                       : base::NullCallback();
  rfh->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(script),
                                        std::move(callback),
                                        ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

BrowseokayTotpTabHelper::BrowseokayTotpTabHelper(
    content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<BrowseokayTotpTabHelper>(*web_contents) {}

BrowseokayTotpTabHelper::~BrowseokayTotpTabHelper() = default;

void BrowseokayTotpTabHelper::DocumentOnLoadCompletedInPrimaryMainFrame() {
  if (!web_contents()) {
    return;
  }
  const GURL& url = web_contents()->GetLastCommittedURL();
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile) {
    return;
  }
  BrowseokayTotpService::GetInstance()->EnsureLoaded(
      profile, base::BindOnce(&BrowseokayTotpTabHelper::OnVaultLoadedForPage,
                              weak_factory_.GetWeakPtr(), url));
}

void BrowseokayTotpTabHelper::OnVaultLoadedForPage(const GURL& expected_url) {
  if (!web_contents() ||
      web_contents()->GetLastCommittedURL() != expected_url) {
    return;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile || !BrowseokayTotpService::GetInstance()->HasEntriesForUrl(
                      profile, expected_url)) {
    return;
  }
  if (last_prompted_url_ == expected_url) {
    return;
  }
  content::RenderFrameHost* rfh = web_contents()->GetPrimaryMainFrame();
  if (!rfh) {
    return;
  }
  rfh->ExecuteJavaScriptInIsolatedWorld(
      kProbeOtpInputsJs,
      base::BindOnce(&BrowseokayTotpTabHelper::OnOtpProbeResult,
                     weak_factory_.GetWeakPtr(), expected_url),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void BrowseokayTotpTabHelper::OnOtpProbeResult(const GURL& expected_url,
                                               base::Value result) {
  if (!result.is_bool() || !result.GetBool() || !web_contents() ||
      web_contents()->GetLastCommittedURL() != expected_url) {
    return;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile) {
    return;
  }
  auto matches = BrowseokayTotpService::GetInstance()->GetMatchingEntriesForUrl(
      profile, expected_url);
  if (matches.empty()) {
    return;
  }
  infobars::ContentInfoBarManager* infobar_manager =
      infobars::ContentInfoBarManager::FromWebContents(web_contents());
  if (!infobar_manager) {
    return;
  }
  // Avoid duplicating our infobar if already shown.
  for (infobars::InfoBar* bar : infobar_manager->infobars()) {
    if (bar->GetIdentifier() ==
        static_cast<infobars::InfoBarDelegate::InfoBarIdentifier>(141)) {
      return;
    }
  }
  last_prompted_url_ = expected_url;
  infobar_manager->AddInfoBar(CreateConfirmInfoBar(
      std::make_unique<BrowseokayTotpInfoBarDelegate>(
          web_contents()->GetWeakPtr(), matches[0].id, matches[0].issuer)));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(BrowseokayTotpTabHelper);

}  // namespace browseokay::totp
