// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_UI_VIEWS_SIDE_PANEL_BROWSEOKAY_AI_BROWSEOKAY_AI_SIDE_PANEL_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_SIDE_PANEL_BROWSEOKAY_AI_BROWSEOKAY_AI_SIDE_PANEL_VIEW_H_

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/browseokay/harness/browseokay_harness_manager.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/webview/webview.h"
#include "url/gurl.h"

class Profile;

namespace content {
class NavigationHandle;
}  // namespace content

// Hosts the DeepSeek Harness Web UI inside the right-hand Browseokay AI Side
// Panel, displaying a local status/error view while the local harness server
// boots and transitioning automatically to the live loopback URL when ready.
class BrowseokayAiSidePanelView
    : public views::WebView,
      public browseokay::BrowseokayHarnessManager::Observer {
  METADATA_HEADER(BrowseokayAiSidePanelView, views::WebView)

 public:
  explicit BrowseokayAiSidePanelView(Profile* profile);
  BrowseokayAiSidePanelView(const BrowseokayAiSidePanelView&) = delete;
  BrowseokayAiSidePanelView& operator=(const BrowseokayAiSidePanelView&) =
      delete;
  ~BrowseokayAiSidePanelView() override;

  // views::WebView:
  void ViewHierarchyChanged(
      const views::ViewHierarchyChangedDetails& details) override;

  // content::WebContentsObserver (via views::WebView):
  void DidStartNavigation(
      content::NavigationHandle* navigation_handle) override;

  // browseokay::BrowseokayHarnessManager::Observer:
  void OnHarnessStateChanged(
      Profile* profile,
      const browseokay::HarnessSnapshot& snapshot) override;

 private:
  void UpdateFromSnapshot(const browseokay::HarnessSnapshot& snapshot);
  void LoadStatusHtml(const std::string& title,
                      const std::string& subtitle,
                      const std::string& model_id,
                      bool is_error);

  raw_ptr<Profile> profile_;
  GURL loaded_url_;
  bool showing_status_page_ = false;
  browseokay::HarnessStatus last_status_ = browseokay::HarnessStatus::kIdle;
  base::ScopedObservation<browseokay::BrowseokayHarnessManager,
                          browseokay::BrowseokayHarnessManager::Observer>
      harness_observation_{this};
};

#endif  // CHROME_BROWSER_UI_VIEWS_SIDE_PANEL_BROWSEOKAY_AI_BROWSEOKAY_AI_SIDE_PANEL_VIEW_H_
