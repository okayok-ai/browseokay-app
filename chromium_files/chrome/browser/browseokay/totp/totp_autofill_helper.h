// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_AUTOFILL_HELPER_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_AUTOFILL_HELPER_H_

#include <string>

#include "base/functional/callback_forward.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"

namespace content {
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

// Detects OTP inputs on loaded pages that match a stored 2FA entry and shows
// a one-click ConfirmInfoBar to verify (Touch ID) and autofill the fresh code.
class BrowseokayTotpTabHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<BrowseokayTotpTabHelper> {
 public:
  BrowseokayTotpTabHelper(const BrowseokayTotpTabHelper&) = delete;
  BrowseokayTotpTabHelper& operator=(const BrowseokayTotpTabHelper&) = delete;
  ~BrowseokayTotpTabHelper() override;

  // content::WebContentsObserver:
  void DocumentOnLoadCompletedInPrimaryMainFrame() override;

 private:
  explicit BrowseokayTotpTabHelper(content::WebContents* web_contents);
  friend class content::WebContentsUserData<BrowseokayTotpTabHelper>;

  void OnVaultLoadedForPage(const GURL& expected_url);
  void OnOtpProbeResult(const GURL& expected_url, base::Value result);

  GURL last_prompted_url_;
  base::WeakPtrFactory<BrowseokayTotpTabHelper> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_AUTOFILL_HELPER_H_
