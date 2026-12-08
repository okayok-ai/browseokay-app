// Copyright 2026 Okayok AI
// macOS auto-update integration via Sparkle 2 (bundled in
// Contents/Frameworks/Sparkle.framework), with a lightweight read-only
// appcast check fallback when Sparkle.framework is not bundled.

#ifndef CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_
#define CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_

#include <string>

#include "base/functional/callback.h"

namespace browseokay {

enum class UpdateCheckState {
  kChecking,
  kUpToDate,
  kUpdateAvailable,
  kReadyToRelaunch,
  kFailed,
};

using UpdateStatusCallback =
    base::RepeatingCallback<void(UpdateCheckState state,
                                 const std::string& version)>;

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

// Returns Browseokay's macOS product version (CFBundleShortVersionString or
// CFBundleVersion), e.g. "0.1.0.4".
std::string GetProductVersionString();

// Checks appcast.xml / GitHub Releases asynchronously and reports status to
// |callback| for the chrome://settings/help About page.
void CheckForUpdateStatus(UpdateStatusCallback callback);

struct CliInstallStatus {
  bool installed = false;
  bool needs_update = false;
  std::string link_path;
  std::string target_path;
};

struct CliInstallResult {
  bool ok = false;
  bool canceled = false;
  std::string link_path;
  std::string target_path;
  std::string error;
};

// Inspects /usr/local/bin/browseokay against the running app bundle.
CliInstallStatus GetCliInstallStatus();

// Installs /usr/local/bin/browseokay ->
// <app>/Contents/Helpers/browseokay-agent/browseokay. Tries unprivileged
// symlink first and falls back to macOS administrator authorization via
// osascript when /usr/local/bin is not writable. Invokes |callback| on the UI
// thread.
void InstallCliInPath(base::OnceCallback<void(CliInstallResult)> callback);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UPDATE_UPDATE_CHECK_H_
