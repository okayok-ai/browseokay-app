// Copyright 2026 Okayok AI
// UI-thread confirm hook. browseokay does not depend on //chrome/browser/ui.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_CHROME_HOOKS_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_CHROME_HOOKS_H_

#include <memory>
#include <string_view>

#include "ui/gfx/geometry/rect.h"

class BrowserWindowInterface;
class Profile;

namespace views {
class View;
}

namespace browseokay {

// Returns true when the user accepts. BrowserView installs the Mac dialog.
using SpaceConfirmFn = bool (*)(BrowserWindowInterface* browser,
                                std::u16string_view title,
                                std::u16string_view message,
                                std::u16string_view accept_label,
                                std::u16string_view cancel_label);

void SetSpaceConfirmFn(SpaceConfirmFn fn);

// Side effect of a browseokay:// navigation. The browser view installs this.
using BrowseokayLaunchFn = void (*)(BrowserWindowInterface* browser,
                                    std::string_view tag);

void SetBrowseokayLaunchFn(BrowseokayLaunchFn fn);

using CreateGlobalAgentWebViewFn =
    std::unique_ptr<views::View> (*)(Profile* profile);
void SetCreateGlobalAgentWebViewFn(CreateGlobalAgentWebViewFn fn);
std::unique_ptr<views::View> CreateGlobalAgentWebView(Profile* profile);

using GetGlobalAgentPanelTopOffsetFn = int (*)(BrowserWindowInterface* browser);
void SetGetGlobalAgentPanelTopOffsetFn(GetGlobalAgentPanelTopOffsetFn fn);
int GetGlobalAgentPanelTopOffset(BrowserWindowInterface* browser);

using InvalidateBrowserLayoutFn = void (*)(BrowserWindowInterface* browser);
void SetInvalidateBrowserLayoutFn(InvalidateBrowserLayoutFn fn);
void InvalidateBrowserLayout(BrowserWindowInterface* browser);

using SetSpacesOverviewModeFn = void (*)(BrowserWindowInterface* browser,
                                         bool active);
void SetSetSpacesOverviewModeFn(SetSpacesOverviewModeFn fn);
void NotifySpacesOverviewModeChanged(BrowserWindowInterface* browser,
                                     bool active);

using GetStageLeftInsetFn = int (*)(BrowserWindowInterface* browser);
void SetGetStageLeftInsetFn(GetStageLeftInsetFn fn);
int GetStageLeftInset(BrowserWindowInterface* browser);

using SetDockedAgentPanelWidthFn = void (*)(BrowserWindowInterface* browser,
                                            int docked_width);
void SetSetDockedAgentPanelWidthFn(SetDockedAgentPanelWidthFn fn);
void NotifyDockedAgentPanelWidthChanged(BrowserWindowInterface* browser,
                                        int docked_width);

// Runs now when a window and the hook exist. Otherwise keeps the tag until
// the first browser view is ready.
void NoteBrowseokayLaunch(BrowserWindowInterface* browser,
                          std::string_view tag);
void ConsumePendingBrowseokayLaunch(BrowserWindowInterface* browser);

// False when the user cancels or the hook is not installed yet.
bool AskSpaceConfirm(BrowserWindowInterface* browser,
                     std::u16string_view title,
                     std::u16string_view message,
                     std::u16string_view accept_label,
                     std::u16string_view cancel_label);

// ego's agent-control chrome: light blue gradient + white dot matrix over the
// tab strip and toolbar, only for the agent-owned Space window. Implemented in
// the UI layer by walking the BrowserView hierarchy, so //chrome/browser/ui is
// still not a dependency of this target. Idempotent.
void SetAgentChrome(BrowserWindowInterface* browser, bool enabled);
// Window resize: keep the toolbar wash sized to its host view.
void SyncAgentChrome(BrowserWindowInterface* browser);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_CHROME_HOOKS_H_
