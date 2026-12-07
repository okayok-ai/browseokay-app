// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_MIGRATE_DIALOG_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_MIGRATE_DIALOG_H_

#include <string>

class Profile;

namespace browseokay {

// Shows or focuses the frameless rounded Browseokay migration / onboarding
// dialog window for |profile|. |mode| may be "onboarding", "import", or
// "export".
void ShowMigrateDialog(Profile* profile, const std::string& mode);

// Closes the frameless migration / onboarding dialog if currently open.
// Returns true if an open dialog was closed.
bool CloseMigrateDialog();

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_MIGRATE_DIALOG_H_
