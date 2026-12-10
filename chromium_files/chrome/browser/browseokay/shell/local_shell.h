// Copyright 2026 Okayok AI
// Local Browseokay shell: prefs, library files, action log, update flag.
// No ego account or model calls. The update flag is filled by update_check.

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

// Mirrors ego's visual/agent prefs under Browseokay's pref naming.
inline constexpr char kAmbientEffectsEnabledPref[] =
    "browseokay.ambient_effects.enabled";
inline constexpr char kAgentSpriteEnabledPref[] =
    "browseokay.agent_sprite.enabled";
inline constexpr char kAgentCursorFloatEnabledPref[] =
    "browseokay.agent_cursor_float.enabled";
inline constexpr char kTaskRingSpinEnabledPref[] =
    "browseokay.task_ring_spin.enabled";
inline constexpr char kActionCollectorEnabledPref[] =
    "browseokay.action_collector.enabled";
inline constexpr char kGlassFrameEnabledPref[] =
    "browseokay.glass_frame.enabled";
inline constexpr char kOnDeviceAiEnabledPref[] =
    "browseokay.on_device_ai.enabled";
inline constexpr char kAccountSignedInPref[] = "browseokay.account.signed_in";
inline constexpr char kAccountUserIdPref[] = "browseokay.account.user_id";
inline constexpr char kAccountLastUserIdPref[] =
    "browseokay.account.last_user_id";
inline constexpr char kAccountNamePref[] = "browseokay.account.name";
inline constexpr char kAccountEmailPref[] = "browseokay.account.email";
inline constexpr char kAccountAvatarUrlPref[] =
    "browseokay.account.avatar_url";
inline constexpr char kAccountAvatarDataPref[] =
    "browseokay.account.avatar_data";
inline constexpr char kAccountPlanPref[] = "browseokay.account.plan";
inline constexpr char kAccountTokenEncryptedPref[] =
    "browseokay.account.token_encrypted";
inline constexpr char kSyncBookmarksEnabledPref[] = "browseokay.sync.bookmarks";
inline constexpr char kSyncHistoryEnabledPref[] = "browseokay.sync.history";
inline constexpr char kSyncReadingListEnabledPref[] =
    "browseokay.sync.reading_list";
inline constexpr char kSyncSettingsEnabledPref[] = "browseokay.sync.settings";
inline constexpr char kSyncExtensionsEnabledPref[] =
    "browseokay.sync.extensions";
inline constexpr char kSyncLastSyncedAtPref[] =
    "browseokay.sync.last_synced_at";
inline constexpr char kSyncLastErrorPref[] = "browseokay.sync.last_error";
inline constexpr char kSyncCountsJsonPref[] = "browseokay.sync.counts_json";
// Set by the startup update check. Default false. LocalUpdateAvailable()
// only reads this; it does not fetch.
inline constexpr char kUpdateAvailablePref[] = "browseokay.update.available";
// Remote CFBundleVersion already shown in the download prompt.
inline constexpr char kUpdatePromptedVersionPref[] =
    "browseokay.update.prompted_version";
inline constexpr char kOnboardingCompletedPref[] =
    "browseokay.onboarding.completed";
inline constexpr char kClosedSpacesPref[] = "browseokay.closed_spaces";
inline constexpr char kSpaceOrderPref[] = "browseokay.space_order";
inline constexpr char kAiAsrModelPref[] = "browseokay.ai.asr_model";
inline constexpr char kAiTranslateModelPref[] = "browseokay.ai.translate_model";
inline constexpr char kAiVisionModelPref[] = "browseokay.ai.vision_model";
inline constexpr char kAiChatModelPref[] = "browseokay.ai.chat_model";
inline constexpr char kTotpRequireTouchIdPref[] =
    "browseokay.totp.require_touch_id";
inline constexpr char kTotpCloudSyncEnabledPref[] =
    "browseokay.totp.cloud_sync_enabled";
inline constexpr char kTotpAllowAgentAutofillPref[] =
    "browseokay.totp.allow_agent_autofill";
inline constexpr char kTotpAllowAgentReadCodePref[] =
    "browseokay.totp.allow_agent_read_code";
inline constexpr char kNtpWallpaperJsonPref[] = "browseokay.ntp.wallpaper_json";
inline constexpr char kNtpDimPref[] = "browseokay.ntp.dim";
inline constexpr char kNtpBlurPref[] = "browseokay.ntp.blur";
inline constexpr char kNtpMinimalModePref[] = "browseokay.ntp.minimal_mode";
inline constexpr char kNtpShowClockPref[] = "browseokay.ntp.show_clock";
inline constexpr char kNtpDailyWallpaperPref[] =
    "browseokay.ntp.daily_wallpaper";
inline constexpr char kNtpDailyLastDatePref[] = "browseokay.ntp.daily_last_date";
inline constexpr char kNtpConfigJsonPref[] = "browseokay.ntp.config_json";
inline constexpr char kNtpSitesJsonPref[] = "browseokay.ntp.sites_json";
inline constexpr char kNtpPendingActionJsonPref[] =
    "browseokay.ntp.pending_action_json";

void RegisterShellLocalStatePrefs(PrefRegistrySimple* registry);
void RegisterShellProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

bool AmbientEffectsEnabled();
void SetAmbientEffectsEnabled(bool enabled);
bool AgentSpriteEnabled();
void SetAgentSpriteEnabled(bool enabled);
bool AgentCursorFloatEnabled();
void SetAgentCursorFloatEnabled(bool enabled);
bool TaskRingSpinEnabled();
void SetTaskRingSpinEnabled(bool enabled);
bool ActionCollectorEnabled();
void SetActionCollectorEnabled(bool enabled);
bool GlassFrameEnabled();
void SetGlassFrameEnabled(bool enabled);
bool OnDeviceAiEnabled();
bool AccountSignedIn(Profile* profile);
void SetAccountSignedIn(Profile* profile, bool signed_in);
void EnsureProfileAccountMigrated(Profile* profile);
bool OnboardingCompleted();
void SetOnboardingCompleted(bool completed);

// Reads browseokay.update.available. The startup check sets it after comparing
// CFBundleVersion with the appcast or GitHub release. Does not block on network.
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
// Returns a side-effect tag: "spaces", "library", "settings", or "".
// Does not register or handle ego://.
std::string RewriteBrowseokayUrl(GURL* url);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SHELL_LOCAL_SHELL_H_
