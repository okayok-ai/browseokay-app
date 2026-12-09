// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/webstore_banner_helper.h"

#include "base/functional/callback_helpers.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace browseokay {

namespace {

constexpr char16_t kHideWebStorePromoBannerJs[] = uR"JS((() => {
  const STYLE_ID = '__browseokay_cws_clean__';
  if (document.getElementById(STYLE_ID)) return;
  const style = document.createElement('style');
  style.id = STYLE_ID;
  style.textContent = `
    section > div[jscontroller]:has(button[jslog^="276336;"]),
    div[jscontroller="o2G9me"]:has(button[jslog^="276336;"]) {
      display: none !important;
    }
  `;
  (document.head || document.documentElement).appendChild(style);
})())JS";

bool IsChromeWebStoreUrl(const GURL& url) {
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS() &&
         url.host() == "chromewebstore.google.com";
}

}  // namespace

BrowseokayWebStoreBannerHelper::BrowseokayWebStoreBannerHelper(
    content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<BrowseokayWebStoreBannerHelper>(
          *web_contents) {}

BrowseokayWebStoreBannerHelper::~BrowseokayWebStoreBannerHelper() = default;

void BrowseokayWebStoreBannerHelper::DOMContentLoaded(
    content::RenderFrameHost* render_frame_host) {
  InjectStyleIfWebStore(render_frame_host);
}

void BrowseokayWebStoreBannerHelper::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle || !navigation_handle->IsInPrimaryMainFrame() ||
      !navigation_handle->HasCommitted()) {
    return;
  }
  InjectStyleIfWebStore(navigation_handle->GetRenderFrameHost());
}

void BrowseokayWebStoreBannerHelper::InjectStyleIfWebStore(
    content::RenderFrameHost* rfh) {
  if (!rfh || !rfh->IsInPrimaryMainFrame() || !rfh->IsRenderFrameLive()) {
    return;
  }
  if (!IsChromeWebStoreUrl(rfh->GetLastCommittedURL())) {
    return;
  }
  rfh->ExecuteJavaScriptInIsolatedWorld(kHideWebStorePromoBannerJs,
                                        base::NullCallback(),
                                        ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(BrowseokayWebStoreBannerHelper);

}  // namespace browseokay
