// Copyright 2026 Okayok AI
// Startup update check against a Sparkle appcast on GitHub Releases.
//
// Sparkle.framework is not linked into this binary. The check only compares
// CFBundleVersion and asks the user to download a notarized DMG. It does not
// download the update zip and does not replace the running app.

#ifndef CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_
#define CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_

namespace browseokay {

// Schedules a check a few seconds after browser start. Safe to call once
// from PostBrowserStart. Returns immediately.
void StartUpdateCheck();

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_
