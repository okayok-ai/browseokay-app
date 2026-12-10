// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/totp_autofill_helper.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"
#include "chrome/browser/browseokay/totp/totp_bubble_view.h"
#include "chrome/browser/browseokay/totp/totp_qr_scanner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/browser/focused_node_details.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/input/web_input_event.h"

namespace browseokay::totp {
namespace {

constexpr int kMaxAutoScansPerUrl = 3;

bool LooksLikeSecurityOrAuthUrl(const GURL& url,
                                const std::u16string& title_u16) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const std::string lower_url = base::ToLowerASCII(url.spec());
  const std::string lower_title =
      base::ToLowerASCII(base::UTF16ToUTF8(title_u16));
  const std::string combined = lower_url + " " + lower_title;
  static constexpr const char* kHints[] = {
      "2fa",        "twofa",       "mfa",          "totp",
      "otp",        "two-factor",  "two_factor",   "two-step",
      "two_step",   "authenticator", "security",   "authentication",
      "account",    "settings",    "profile",      "verify",
      "安全",       "验证",        "两步",
  };
  for (const char* hint : kHints) {
    if (combined.find(hint) != std::string::npos) {
      return true;
    }
  }
  return false;
}

// Lightweight <1ms gate: returns { shouldScan, hasOtpInput, directOtpUri }.
// Zero false-positive cost because surface capture only fires when a visible
// roughly-square element appears on a page with clear 2FA/setup keywords.
constexpr char16_t kProbeSetupQrGateJs[] = uR"JS(
(() => {
  const isVisible = (el) => {
    if (!el) return false;
    const st = window.getComputedStyle(el);
    if (!st || st.display === 'none' || st.visibility === 'hidden' || st.opacity === '0') {
      return false;
    }
    const r = el.getBoundingClientRect();
    return r.width > 0 && r.height > 0;
  };
  const directLink = document.querySelector('a[href^="otpauth://"], a[href^="otpauth-migration://"]');
  const directOtpUri = directLink ? (directLink.getAttribute('href') || '') : '';

  const inputs = Array.from(document.querySelectorAll('input')).filter((el) => {
    return !el.disabled && !el.readOnly && isVisible(el);
  });
  const singleOtp = inputs.some((el) => {
    if (el.maxLength === 1) return false;
    const t = (el.type || 'text').toLowerCase();
    if (t === 'password' || t === 'email' || t === 'search' || t === 'hidden') return false;
    const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
    const aria = (el.getAttribute('aria-label') || '').toLowerCase();
    const meta = ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '') + ' ' + aria).toLowerCase();
    return ac === 'one-time-code' ||
           /(?:^|[^a-z])(otp|totp|2fa|mfa|verification|passcode|authcode|app_otp)(?:$|[^a-z])|验证码|动态码/.test(meta);
  });
  const splitOtp = inputs.filter((el) => el.maxLength === 1).length >= 6;
  const hasOtpInput = Boolean(singleOtp || splitOtp);

  if (directOtpUri) {
    return { shouldScan: false, hasOtpInput, directOtpUri };
  }

  const dialogText = ((document.querySelector('[role="dialog"], dialog')?.innerText) || '').slice(0, 2000);
  const hay = ((location.href || '') + ' ' + (document.title || '') + ' ' +
               dialogText + ' ' +
               ((document.body && document.body.innerText) || '').slice(0, 8000)).toLowerCase();
  const hasKeyword = /(2fa|mfa|totp|two-factor|two_factor|two-step|two_step|authenticator|setup key|无法扫描|身份验证器|验证器|两步验证|双重验证)/.test(hay);
  if (!hasKeyword) {
    return { shouldScan: false, hasOtpInput, directOtpUri: '' };
  }

  const vw = window.innerWidth || 1280;
  const vh = window.innerHeight || 800;
  const candidates = document.querySelectorAll('img, canvas, svg, table');
  let hasSquareQr = false;
  for (const el of candidates) {
    if (!isVisible(el)) continue;
    const r = el.getBoundingClientRect();
    if (r.width < 85 || r.height < 85 || r.width > 460 || r.height > 460) continue;
    const ratio = r.width / r.height;
    if (ratio < 0.78 || ratio > 1.28) continue;
    if (r.bottom < 0 || r.top > vh || r.right < 0 || r.left > vw) continue;
    hasSquareQr = true;
    break;
  }
  return { shouldScan: hasSquareQr, hasOtpInput, directOtpUri: '' };
})()
)JS";

// Checks whether `rfh` currently has a visible single or split OTP input.
constexpr char16_t kCheckHasVisibleOtpInputJs[] = uR"JS(
(() => {
  const isVisible = (el) => {
    if (!el || el.disabled || el.readOnly) return false;
    const st = window.getComputedStyle(el);
    if (!st || st.display === 'none' || st.visibility === 'hidden' || st.opacity === '0') {
      return false;
    }
    const r = el.getBoundingClientRect();
    return r.width > 0 && r.height > 0;
  };
  const inputs = Array.from(document.querySelectorAll('input')).filter(isVisible);
  if (inputs.filter((el) => el.maxLength === 1).length >= 6) return true;
  return inputs.some((el) => {
    if (el.maxLength === 1) return false;
    const t = (el.type || 'text').toLowerCase();
    if (t === 'password' || t === 'email' || t === 'search' || t === 'hidden') return false;
    const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
    const aria = (el.getAttribute('aria-label') || '').toLowerCase();
    const meta = ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '') + ' ' + aria).toLowerCase();
    return ac === 'one-time-code' ||
           /(?:^|[^a-z])(otp|totp|2fa|mfa|verification|passcode|authcode|app_otp)(?:$|[^a-z])|验证码|动态码/.test(meta);
  });
})()
)JS";

// Checks whether document.activeElement matches our 3 clean OTP input rules.
constexpr char16_t kCheckActiveOtpInputJs[] = uR"JS(
(() => {
  const el = document.activeElement;
  if (!el || el.tagName !== 'INPUT' || el.disabled || el.readOnly) return false;
  if ((el.value || '').trim().length > 0) return false;
  const st = window.getComputedStyle(el);
  if (!st || st.display === 'none' || st.visibility === 'hidden') return false;
  const t = (el.type || 'text').toLowerCase();
  if (t === 'password' || t === 'email' || t === 'search' || t === 'url' || t === 'date' || t === 'hidden') {
    return false;
  }
  const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
  if (ac === 'one-time-code') return true;
  const aria = (el.getAttribute('aria-label') || '').toLowerCase();
  const meta = ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '') + ' ' + aria).toLowerCase();
  if (/(password|email|username|search|phone|zip|card|cvv)/.test(meta)) {
    return false;
  }
  if (/(?:^|[^a-z])(otp|totp|2fa|mfa|verification|passcode|authcode|app_otp)(?:$|[^a-z])|验证码|动态码/.test(meta)) {
    return true;
  }
  if (el.maxLength === 1) {
    const visibleSingles = Array.from(document.querySelectorAll('input')).filter((i) => {
      if (i.disabled || i.readOnly || i.maxLength !== 1) return false;
      const s = window.getComputedStyle(i);
      return s && s.display !== 'none' && s.visibility !== 'hidden' && i.getClientRects().length > 0;
    });
    if (visibleSingles.length >= 6) return true;
  }
  return false;
})()
)JS";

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
                 /(?:^|[^a-z])(otp|totp|2fa|digits|authcode|mfa|verification|passcode|app_otp)(?:$|[^a-z])|验证码|动态码/.test(meta);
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

void CheckHasVisibleOtpInput(content::RenderFrameHost* rfh,
                             base::OnceCallback<void(bool has_input)> done) {
  if (!rfh || !rfh->IsRenderFrameLive()) {
    std::move(done).Run(false);
    return;
  }
  rfh->ExecuteJavaScriptInIsolatedWorld(
      kCheckHasVisibleOtpInputJs,
      base::BindOnce(
          [](base::OnceCallback<void(bool)> cb, base::Value val) {
            std::move(cb).Run(val.is_bool() && val.GetBool());
          },
          std::move(done)),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

BrowseokayTotpTabHelper::BrowseokayTotpTabHelper(
    content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<BrowseokayTotpTabHelper>(*web_contents) {}

BrowseokayTotpTabHelper::~BrowseokayTotpTabHelper() = default;

void BrowseokayTotpTabHelper::OnUserHandledSetupQr(
    const std::string& otpauth_uri,
    bool filled_now) {
  if (!otpauth_uri.empty()) {
    handled_qr_uris_.insert(otpauth_uri);
  }
  const GURL url =
      web_contents() ? web_contents()->GetLastCommittedURL() : GURL();
  if (filled_now) {
    if (url.is_valid()) {
      detected_setup_qr_url_ = url;
      last_fill_prompted_url_ = url;
    }
  } else {
    detected_setup_qr_url_ = GURL();
    last_fill_prompted_url_ = GURL();
  }
}

void BrowseokayTotpTabHelper::SuppressFocusFillForCurrentUrl() {
  if (!web_contents()) {
    return;
  }
  const GURL url = web_contents()->GetLastCommittedURL();
  if (url.is_valid()) {
    last_fill_prompted_url_ = url;
  }
}

void BrowseokayTotpTabHelper::DocumentOnLoadCompletedInPrimaryMainFrame() {
  ScheduleSetupQrProbe(base::Milliseconds(550), /*reset_url_budget=*/true,
                       /*allow_followup_retry=*/false);
}

void BrowseokayTotpTabHelper::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle || !navigation_handle->IsInPrimaryMainFrame() ||
      !navigation_handle->HasCommitted()) {
    return;
  }
  const GURL& url = navigation_handle->GetURL();
  if (url != last_scanned_url_) {
    url_auto_scans_ = 0;
    detected_setup_qr_url_ = GURL();
    last_fill_prompted_url_ = GURL();
    handled_qr_uris_.clear();
  }
  if (navigation_handle->IsSameDocument() &&
      LooksLikeSecurityOrAuthUrl(url, web_contents()->GetTitle())) {
    ScheduleSetupQrProbe(base::Milliseconds(600), /*reset_url_budget=*/false,
                         /*allow_followup_retry=*/true);
  }
}

void BrowseokayTotpTabHelper::DidGetUserInteraction(
    const blink::WebInputEvent& event) {
  // WebContentsObserver::DidGetUserInteraction receives kMouseDown, kTouchStart,
  // kGestureTap, kRawKeyDown, etc. (never kMouseUp). Use a short initial delay
  // plus one follow-up retry so async XHR modals like Vercel are caught reliably.
  const auto type = event.GetType();
  if ((type != blink::WebInputEvent::Type::kMouseDown &&
       type != blink::WebInputEvent::Type::kTouchStart &&
       type != blink::WebInputEvent::Type::kGestureTap) ||
      !web_contents()) {
    return;
  }
  if (LooksLikeSecurityOrAuthUrl(web_contents()->GetLastCommittedURL(),
                                 web_contents()->GetTitle())) {
    ScheduleSetupQrProbe(base::Milliseconds(850), /*reset_url_budget=*/false,
                         /*allow_followup_retry=*/true);
  }
}

void BrowseokayTotpTabHelper::ScheduleSetupQrProbe(base::TimeDelta delay,
                                                   bool reset_url_budget,
                                                   bool allow_followup_retry) {
  if (!web_contents()) {
    return;
  }
  const GURL& url = web_contents()->GetLastCommittedURL();
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  if (reset_url_budget || url != last_scanned_url_) {
    last_scanned_url_ = url;
    url_auto_scans_ = 0;
  }
  if (detected_setup_qr_url_ == url) {
    return;
  }
  setup_probe_timer_.Start(
      FROM_HERE, delay,
      base::BindOnce(&BrowseokayTotpTabHelper::RunSetupQrGate,
                     weak_factory_.GetWeakPtr(), allow_followup_retry));
}

void BrowseokayTotpTabHelper::RunSetupQrGate(bool allow_followup_retry) {
  if (!web_contents() || setup_scan_in_flight_) {
    return;
  }
  const GURL url = web_contents()->GetLastCommittedURL();
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
      detected_setup_qr_url_ == url ||
      url_auto_scans_ >= kMaxAutoScansPerUrl ||
      IsTotpBubbleShowingForWebContents(web_contents())) {
    return;
  }
  content::RenderFrameHost* rfh = web_contents()->GetPrimaryMainFrame();
  if (!rfh || !rfh->IsRenderFrameLive()) {
    return;
  }
  rfh->ExecuteJavaScriptInIsolatedWorld(
      kProbeSetupQrGateJs,
      base::BindOnce(&BrowseokayTotpTabHelper::OnSetupQrGateResult,
                     weak_factory_.GetWeakPtr(), url, allow_followup_retry),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void BrowseokayTotpTabHelper::OnSetupQrGateResult(const GURL& expected_url,
                                                  bool allow_followup_retry,
                                                  base::Value result) {
  if (!web_contents() || !result.is_dict() ||
      web_contents()->GetLastCommittedURL() != expected_url ||
      detected_setup_qr_url_ == expected_url) {
    return;
  }
  const base::DictValue& dict = result.GetDict();
  const bool has_otp_input = dict.FindBool("hasOtpInput").value_or(false);
  if (const std::string* direct_uri = dict.FindString("directOtpUri");
      direct_uri && !direct_uri->empty()) {
    PresentQrImportCandidate(expected_url, *direct_uri, has_otp_input);
    return;
  }
  if (!dict.FindBool("shouldScan").value_or(false)) {
    if (allow_followup_retry) {
      ScheduleSetupQrProbe(base::Milliseconds(1300),
                           /*reset_url_budget=*/false,
                           /*allow_followup_retry=*/false);
    }
    return;
  }
  if (url_auto_scans_ >= kMaxAutoScansPerUrl || setup_scan_in_flight_) {
    return;
  }

  ++url_auto_scans_;
  setup_scan_in_flight_ = true;
  CaptureAndScanQrFromWebContents(
      web_contents(), std::nullopt,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayTotpTabHelper> self, GURL url,
             bool has_input, QrScanResult res) {
            if (!self) {
              return;
            }
            self->setup_scan_in_flight_ = false;
            self->OnSetupQrSurfaceScanned(url, has_input,
                                          std::move(res.otpauth_uri));
          },
          weak_factory_.GetWeakPtr(), expected_url, has_otp_input));
}

void BrowseokayTotpTabHelper::OnSetupQrSurfaceScanned(const GURL& expected_url,
                                                      bool page_has_otp_input,
                                                      std::string otpauth_uri) {
  if (otpauth_uri.empty() || !web_contents() ||
      web_contents()->GetLastCommittedURL() != expected_url) {
    return;
  }
  PresentQrImportCandidate(expected_url, std::move(otpauth_uri),
                           page_has_otp_input);
}

void BrowseokayTotpTabHelper::PresentQrImportCandidate(
    const GURL& expected_url,
    std::string otpauth_uri,
    bool page_has_otp_input) {
  if (otpauth_uri.empty() || handled_qr_uris_.contains(otpauth_uri) ||
      !web_contents() || web_contents()->GetLastCommittedURL() != expected_url) {
    return;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile) {
    return;
  }
  BrowseokayTotpService::GetInstance()->EnsureLoaded(
      profile,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayTotpTabHelper> self, GURL url,
             std::string uri, bool has_input) {
            if (!self || !self->web_contents() ||
                self->web_contents()->GetLastCommittedURL() != url) {
              return;
            }
            Profile* p = Profile::FromBrowserContext(
                self->web_contents()->GetBrowserContext());
            if (!p) {
              return;
            }
            auto candidate =
                BrowseokayTotpService::GetInstance()->InspectQrUriForImport(
                    p, uri, url.host());
            if (!candidate) {
              return;
            }
            self->handled_qr_uris_.insert(uri);
            if (candidate->is_exact_duplicate) {
              if (!candidate->domain_already_bound) {
                BrowseokayTotpService::GetInstance()->SaveOrUpdateFromUri(
                    p, uri, url.host(), /*replace_existing=*/false,
                    base::DoNothing());
              }
              return;
            }
            self->detected_setup_qr_url_ = url;
            ShowTotpQrImportBubbleForWebContents(
                self->web_contents(), std::move(*candidate), has_input);
          },
          weak_factory_.GetWeakPtr(), expected_url, std::move(otpauth_uri),
          page_has_otp_input));
}

void BrowseokayTotpTabHelper::OnFocusChangedInPage(
    const content::FocusedNodeDetails& details) {
  if (!web_contents() ||
      details.editable_level == content::EditableLevel::kNotEditable) {
    return;
  }
  const GURL url = web_contents()->GetLastCommittedURL();
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
      detected_setup_qr_url_ == url || last_fill_prompted_url_ == url ||
      IsTotpBubbleShowingForWebContents(web_contents())) {
    return;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile || !BrowseokayTotpService::GetInstance()->HasEntriesForUrl(
                      profile, url)) {
    return;
  }
  content::RenderFrameHost* rfh = web_contents()->GetFocusedFrame();
  if (!rfh || !rfh->IsRenderFrameLive()) {
    rfh = web_contents()->GetPrimaryMainFrame();
  }
  if (!rfh || !rfh->IsRenderFrameLive()) {
    return;
  }
  rfh->ExecuteJavaScriptInIsolatedWorld(
      kCheckActiveOtpInputJs,
      base::BindOnce(&BrowseokayTotpTabHelper::OnActiveInputOtpCheck,
                     weak_factory_.GetWeakPtr(), url),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void BrowseokayTotpTabHelper::OnActiveInputOtpCheck(const GURL& expected_url,
                                                    base::Value result) {
  if (!result.is_bool() || !result.GetBool() || !web_contents() ||
      web_contents()->GetLastCommittedURL() != expected_url ||
      detected_setup_qr_url_ == expected_url ||
      last_fill_prompted_url_ == expected_url ||
      IsTotpBubbleShowingForWebContents(web_contents())) {
    return;
  }
  last_fill_prompted_url_ = expected_url;
  ShowTotpListBubbleForWebContents(web_contents(), /*from_autofocus=*/true);
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(BrowseokayTotpTabHelper);

}  // namespace browseokay::totp
