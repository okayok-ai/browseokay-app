// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_AUTOFILL_HELPER_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_AUTOFILL_HELPER_H_

#include <string>

#include "base/functional/callback_forward.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"

namespace blink {
class WebInputEvent;
}

namespace content {
struct FocusedNodeDetails;
class NavigationHandle;
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace browseokay::totp {

// Fills an OTP code into single-box or 6-box split inputs inside `rfh`
// using the isolated Chrome internal world.
void FillOtpInRenderFrame(content::RenderFrameHost* rfh,
                          const std::string& code);

// Same as FillOtpInRenderFrame, reporting whether an input was filled and
// which strategy matched ("split", "single", "focused", or "none").
void FillOtpInRenderFrameWithResult(
    content::RenderFrameHost* rfh,
    const std::string& code,
    base::OnceCallback<void(bool filled, std::string kind)> done);

// Balanced two-stage 2FA assistant on a tab:
// - Stage A (Setup/Rebind QR): lightweight keyword + visible-square DOM gate
//   followed by a single offline CopyFromSurface QR decode confirming otpauth://.
// - Stage B (Login Fill): triggers the native 2FA bubble only when focusing an
//   OTP input on a domain that already has saved 2FA entries (and is not on
//   a setup QR screen).
class BrowseokayTotpTabHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<BrowseokayTotpTabHelper> {
 public:
  BrowseokayTotpTabHelper(const BrowseokayTotpTabHelper&) = delete;
  BrowseokayTotpTabHelper& operator=(const BrowseokayTotpTabHelper&) = delete;
  ~BrowseokayTotpTabHelper() override;

  // Called when the user explicitly confirms saving/updating a setup QR in
  // the bubble so any subsequent OTP step (e.g. multi-step modal Next page)
  // can immediately trigger focus-fill without mutual-exclusion blocking.
  void OnUserSavedSetupQr();

  // content::WebContentsObserver:
  void DocumentOnLoadCompletedInPrimaryMainFrame() override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DidGetUserInteraction(const blink::WebInputEvent& event) override;
  void OnFocusChangedInPage(
      const content::FocusedNodeDetails& details) override;

 private:
  explicit BrowseokayTotpTabHelper(content::WebContents* web_contents);
  friend class content::WebContentsUserData<BrowseokayTotpTabHelper>;

  void ScheduleSetupQrProbe(base::TimeDelta delay,
                            bool reset_url_budget,
                            bool allow_followup_retry = false);
  void RunSetupQrGate(bool allow_followup_retry);
  void OnSetupQrGateResult(const GURL& expected_url,
                           bool allow_followup_retry,
                           base::Value result);
  void OnSetupQrSurfaceScanned(const GURL& expected_url,
                               bool page_has_otp_input,
                               std::string otpauth_uri);
  void PresentQrImportCandidate(const GURL& expected_url,
                                std::string otpauth_uri,
                                bool page_has_otp_input);

  void OnActiveInputOtpCheck(const GURL& expected_url, base::Value result);

  GURL last_scanned_url_;
  int url_auto_scans_ = 0;
  bool setup_scan_in_flight_ = false;
  GURL detected_setup_qr_url_;
  GURL last_fill_prompted_url_;
  base::OneShotTimer setup_probe_timer_;
  base::WeakPtrFactory<BrowseokayTotpTabHelper> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_AUTOFILL_HELPER_H_
