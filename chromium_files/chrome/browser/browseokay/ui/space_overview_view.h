// Copyright 2026 Okayok AI
// Toolbar entry points for the Space card list and the agent-connection chip.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERVIEW_VIEW_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERVIEW_VIEW_H_

#include <memory>

class BrowserWindowInterface;

namespace views {
class View;
}

namespace browseokay {

// One card per task space. The button tooltip is ego's workspace sentence.
// Trailing tab-strip spacer reserving room for the global top-right button.
std::unique_ptr<views::View> CreateSpaceOverviewButton(
    BrowserWindowInterface* browser);

// Single global top-right circular Spaces / Task-count button mounted at the
// topmost layer of BrowserView (above both Agent scrim and Spaces overview).
std::unique_ptr<views::View> CreateGlobalSpacesButton(
    BrowserWindowInterface* browser);

// Single global top-right circular AI Assistant toggle button mounted directly
// to the left of CreateGlobalSpacesButton.
std::unique_ptr<views::View> CreateGlobalAgentButton(
    BrowserWindowInterface* browser);

// Shown while at least one agent socket is open. Click drops every socket.
std::unique_ptr<views::View> CreateAgentConnectionButton();

// Space Manager popup. Cmd+Shift+S and the File menu call this.
void ShowSpaceOverview(BrowserWindowInterface* browser);
// "Name this Space" prompt for the active Space window.
void ShowNameSpacePrompt(BrowserWindowInterface* browser);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERVIEW_VIEW_H_
