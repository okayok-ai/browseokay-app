// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_WEBSTORE_BANNER_HELPER_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_WEBSTORE_BANNER_HELPER_H_

#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace content {
class NavigationHandle;
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace browseokay {

// Hides the "Switch to Chrome to install extensions and themes" promo banner
// on chromewebstore.google.com without altering HTTP User-Agent or Client Hints.
class BrowseokayWebStoreBannerHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<BrowseokayWebStoreBannerHelper> {
 public:
  BrowseokayWebStoreBannerHelper(const BrowseokayWebStoreBannerHelper&) =
      delete;
  BrowseokayWebStoreBannerHelper& operator=(
      const BrowseokayWebStoreBannerHelper&) = delete;
  ~BrowseokayWebStoreBannerHelper() override;

  // content::WebContentsObserver:
  void DOMContentLoaded(content::RenderFrameHost* render_frame_host) override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;

 private:
  explicit BrowseokayWebStoreBannerHelper(content::WebContents* web_contents);
  friend class content::WebContentsUserData<BrowseokayWebStoreBannerHelper>;

  void InjectStyleIfWebStore(content::RenderFrameHost* rfh);

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_WEBSTORE_BANNER_HELPER_H_
