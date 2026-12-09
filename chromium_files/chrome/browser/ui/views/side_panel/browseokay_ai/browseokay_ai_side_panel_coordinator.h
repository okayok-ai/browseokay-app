// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_UI_VIEWS_SIDE_PANEL_BROWSEOKAY_AI_BROWSEOKAY_AI_SIDE_PANEL_COORDINATOR_H_
#define CHROME_BROWSER_UI_VIEWS_SIDE_PANEL_BROWSEOKAY_AI_BROWSEOKAY_AI_SIDE_PANEL_COORDINATOR_H_

#include "base/memory/raw_ref.h"
#include "chrome/browser/ui/side_panel/side_panel_enums.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class Profile;
class SidePanelRegistry;

// Manages registration and opening of the global Browseokay AI Side Panel entry
// backed by DeepSeek Harness.
class BrowseokayAiSidePanelCoordinator {
 public:
  DECLARE_USER_DATA(BrowseokayAiSidePanelCoordinator);

  BrowseokayAiSidePanelCoordinator(BrowserWindowInterface* interface,
                                   Profile* profile);
  BrowseokayAiSidePanelCoordinator(const BrowseokayAiSidePanelCoordinator&) =
      delete;
  BrowseokayAiSidePanelCoordinator& operator=(
      const BrowseokayAiSidePanelCoordinator&) = delete;
  ~BrowseokayAiSidePanelCoordinator();

  static BrowseokayAiSidePanelCoordinator* From(
      BrowserWindowInterface* interface);

  void CreateAndRegisterEntry(SidePanelRegistry* global_registry);
  void Show(SidePanelOpenTrigger trigger =
                SidePanelOpenTrigger::kPinnedEntryToolbarButton);

 private:
  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<Profile> profile_;
  ui::ScopedUnownedUserData<BrowseokayAiSidePanelCoordinator>
      scoped_unowned_user_data_;
};

#endif  // CHROME_BROWSER_UI_VIEWS_SIDE_PANEL_BROWSEOKAY_AI_BROWSEOKAY_AI_SIDE_PANEL_COORDINATOR_H_
