// Copyright 2026 Okayok AI

#include "chrome/browser/ui/views/side_panel/browseokay_ai/browseokay_ai_side_panel_coordinator.h"

#include <memory>

#include "base/check_deref.h"
#include "base/functional/bind.h"
#include "base/time/time.h"
#include "chrome/browser/browseokay/harness/browseokay_harness_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/views/side_panel/browseokay_ai/browseokay_ai_side_panel_view.h"
#include "content/public/browser/browser_thread.h"

namespace {

constexpr int kBrowseokayAiDefaultContentWidth = 440;

std::unique_ptr<views::View> CreateBrowseokayAiWebView(
    Profile* profile,
    SidePanelEntryScope& scope) {
  return std::make_unique<BrowseokayAiSidePanelView>(profile);
}

int GetDefaultContentWidth() {
  return kBrowseokayAiDefaultContentWidth;
}

}  // namespace

DEFINE_USER_DATA(BrowseokayAiSidePanelCoordinator);

// static
BrowseokayAiSidePanelCoordinator* BrowseokayAiSidePanelCoordinator::From(
    BrowserWindowInterface* interface) {
  return interface ? Get(interface->GetUnownedUserDataHost()) : nullptr;
}

BrowseokayAiSidePanelCoordinator::BrowseokayAiSidePanelCoordinator(
    BrowserWindowInterface* interface,
    Profile* profile)
    : browser_(CHECK_DEREF(interface)),
      profile_(CHECK_DEREF(profile)),
      scoped_unowned_user_data_(interface->GetUnownedUserDataHost(), *this) {}

BrowseokayAiSidePanelCoordinator::~BrowseokayAiSidePanelCoordinator() = default;

void BrowseokayAiSidePanelCoordinator::CreateAndRegisterEntry(
    SidePanelRegistry* global_registry) {
  global_registry->Register(std::make_unique<SidePanelEntry>(
      SidePanelEntry::Key(SidePanelEntry::Id::kBrowseokayAi),
      base::BindRepeating(&CreateBrowseokayAiWebView, &profile_.get()),
      base::BindRepeating(&GetDefaultContentWidth)));

  // Prewarm the local AI side-panel backend briefly after window creation so
  // clicking the toolbar button opens the chat UI immediately.
  if (!profile_->IsOffTheRecord()) {
    content::GetUIThreadTaskRunner({})->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<Profile> profile_weak) {
              if (Profile* p = profile_weak.get()) {
                browseokay::BrowseokayHarnessManager::GetInstance()
                    ->EnsureStarted(p);
              }
            },
            profile_->GetWeakPtr()),
        base::Milliseconds(1500));
  }
}

void BrowseokayAiSidePanelCoordinator::Show(SidePanelOpenTrigger trigger) {
  if (auto* side_panel_ui = SidePanelUI::From(&browser_.get())) {
    side_panel_ui->Show(SidePanelEntryId::kBrowseokayAi, trigger);
  }
}
