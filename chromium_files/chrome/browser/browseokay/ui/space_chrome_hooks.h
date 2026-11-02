// Copyright 2026 Okayok AI
// UI-thread confirm hook. browseokay does not depend on //chrome/browser/ui.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_CHROME_HOOKS_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_CHROME_HOOKS_H_

#include <string_view>

class BrowserWindowInterface;

namespace browseokay {

// Returns true when the user accepts. BrowserView installs the Mac dialog.
using SpaceConfirmFn = bool (*)(BrowserWindowInterface* browser,
                                std::u16string_view title,
                                std::u16string_view message,
                                std::u16string_view accept_label,
                                std::u16string_view cancel_label);

void SetSpaceConfirmFn(SpaceConfirmFn fn);

// False when the user cancels or the hook is not installed yet.
bool AskSpaceConfirm(BrowserWindowInterface* browser,
                     std::u16string_view title,
                     std::u16string_view message,
                     std::u16string_view accept_label,
                     std::u16string_view cancel_label);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_CHROME_HOOKS_H_
