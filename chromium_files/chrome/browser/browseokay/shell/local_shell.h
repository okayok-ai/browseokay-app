// Copyright 2026 Okayok AI
// Local Browseokay shell: prefs, library files, action log, update flag.
// No ego account, model, or update server calls.

#ifndef CHROME_BROWSER_BROWSEOKAY_SHELL_LOCAL_SHELL_H_
#define CHROME_BROWSER_BROWSEOKAY_SHELL_LOCAL_SHELL_H_

#include <string>

#include "base/containers/span.h"
#include "base/files/file_path.h"

class BrowserWindowInterface;
class GURL;
class PrefRegistrySimple;
class Profile;

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace browseokay {

// Mirrors ego.agent_sprite.enabled under Browseokay's pref naming.
inline constexpr char kAgentSpriteEnabledPref[] =
    "browseokay.agent_sprite.enabled";
inline constexpr char kActionCollectorEnabledPref[] =
    "browseokay.action_collector.enabled";
inline constexpr char kAskSidebarVisiblePref[] =
    "browseokay.ask_sidebar.visible";
inline constexpr char kGlassFrameEnabledPref[] =
    "browseokay.glass_frame.enabled";
inline constexpr char kOnDeviceAiEnabledPref[] =
    "browseokay.on_device_ai.enabled";
inline constexpr char kAccountSignedInPref[] = "browseokay.account.signed_in";
// Offline stand-in for the updater. Default false. Nothing fetches a server.
inline constexpr char kUpdateAvailablePref[] = "browseokay.update.available";
inline constexpr char kClosedSpacesPref[] = "browseokay.closed_spaces";

void RegisterShellLocalStatePrefs(PrefRegistrySimple* registry);
void RegisterShellProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

bool AgentSpriteEnabled();
void SetAgentSpriteEnabled(bool enabled);
bool ActionCollectorEnabled();
void SetActionCollectorEnabled(bool enabled);
bool GlassFrameEnabled();
void SetGlassFrameEnabled(bool enabled);
bool AskSidebarVisible();
void SetAskSidebarVisible(bool visible);
bool OnDeviceAiEnabled();
bool AccountSignedIn();
void SetAccountSignedIn(bool signed_in);

// No local updater. Always false unless a test flips the offline pref.
bool LocalUpdateAvailable();

// Record clicks, keys, and scrolls while the collector pref is on.
// Screenshot capture is intentionally omitted to keep the shell light.
void WatchBrowserActions(BrowserWindowInterface* browser);
void UnwatchBrowserActions(BrowserWindowInterface* browser);

base::FilePath LibraryDirectory(Profile* profile);
bool SaveTextToLibrary(Profile* profile, const std::string& text);
bool SavePageToLibrary(Profile* profile,
                       const std::string& url,
                       const std::string& title);
bool SaveImageBytesToLibrary(Profile* profile,
                             const std::string& name,
                             base::span<const uint8_t> bytes);
// Rewrites browseokay:// to a chrome:// URL the tab can load.
// Returns a side-effect tag: "spaces", "ask", "library", "settings", or "".
// Does not register or handle ego://.
std::string RewriteBrowseokayUrl(GURL* url);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SHELL_LOCAL_SHELL_H_
