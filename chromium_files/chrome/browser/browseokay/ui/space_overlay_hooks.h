// Copyright 2026 Okayok AI
// BrowserView registers the attach fn so browseokay never deps //chrome/browser/ui.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_HOOKS_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_HOOKS_H_

class BrowserWindowInterface;

namespace browseokay {

using AttachSpaceOverlayFn = void (*)(BrowserWindowInterface* browser);

void SetAttachSpaceOverlayFn(AttachSpaceOverlayFn fn);
void RequestAttachSpaceOverlay(BrowserWindowInterface* browser);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_HOOKS_H_
