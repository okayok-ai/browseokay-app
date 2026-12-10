// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_BUBBLE_VIEW_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_BUBBLE_VIEW_H_

#include <memory>
#include <string>

#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}

namespace views {
class View;
}

namespace browseokay::totp {

// Creates the toolbar icon button for Browseokay's built-in 2FA authenticator.
// Anchors the adaptive native 2FA bubble (both user-invoked and auto-triggered).
std::unique_ptr<views::View> CreateTotpToolbarButton(
    BrowserWindowInterface* browser);

// Opens (or toggles) the native 2FA list bubble for `web_contents`.
void ShowTotpListBubbleForWebContents(content::WebContents* web_contents,
                                      bool from_autofocus);

// Opens the native 2FA QR import / update confirmation bubble for `candidate`.
void ShowTotpQrImportBubbleForWebContents(content::WebContents* web_contents,
                                          QrImportCandidate candidate,
                                          bool page_has_otp_input);

// Opens the native 2FA bubble displaying a status or error message.
void ShowTotpStatusBubbleForWebContents(content::WebContents* web_contents,
                                        const std::string& title,
                                        const std::string& message,
                                        bool allow_rescan);

// Returns true if a native 2FA bubble is currently open for `web_contents`.
bool IsTotpBubbleShowingForWebContents(content::WebContents* web_contents);

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_BUBBLE_VIEW_H_
