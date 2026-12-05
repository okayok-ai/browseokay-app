// Copyright 2026 Okayok AI
// macOS auto-update integration via Sparkle 2 (bundled in
// Contents/Frameworks/Sparkle.framework), with a lightweight read-only
// appcast check fallback when Sparkle.framework is not bundled.

#ifndef CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_
#define CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_

namespace browseokay {

// Initializes Sparkle 2 automatic updates (background checks, Ed25519
// verification, silent download, and install-on-quit) shortly after browser
// startup. Falls back to a non-installing appcast check if Sparkle.framework
// is missing from the bundle. Safe to call more than once; no-op outside macOS
// and during automated agent-channel E2E runs.
void StartUpdateCheck();

// Triggers an explicit user-initiated Sparkle update check (or fallback check
// if Sparkle.framework is not loaded).
void CheckForUpdatesNow();

// Returns true once Sparkle 2's SPUStandardUpdaterController is active.
bool IsSparkleUpdaterActive();

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_
