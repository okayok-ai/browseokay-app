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
std::unique_ptr<views::View> CreateSpaceOverviewButton(
    BrowserWindowInterface* browser);

// Shown while at least one agent socket is open. Click drops every socket.
std::unique_ptr<views::View> CreateAgentConnectionButton();

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERVIEW_VIEW_H_
