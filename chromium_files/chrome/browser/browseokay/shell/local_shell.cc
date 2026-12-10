// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/shell/local_shell.h"

#include <map>
#include <memory>
#include <utility>

#include "base/files/file_util.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "base/values.h"
#include "base/containers/span.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

base::FilePath ActionLogDir(Profile* profile) {
  if (!profile) {
    return {};
  }
  return profile->GetPath().AppendASCII("Browseokay Action Log");
}

bool EnsureDir(const base::FilePath& dir) {
  return !dir.empty() && base::CreateDirectory(dir);
}

std::string Stamp() {
  return base::NumberToString(
      base::Time::Now().InMillisecondsSinceUnixEpoch());
}

PrefService* LocalState() {
  return g_browser_process ? g_browser_process->local_state() : nullptr;
}

bool LocalBool(const char* path) {
  PrefService* prefs = LocalState();
  return prefs && prefs->GetBoolean(path);
}

void SetLocalBool(const char* path, bool value) {
  if (PrefService* prefs = LocalState()) {
    prefs->SetBoolean(path, value);
  }
}

// One WebContents. Pref is checked before any write so turning the
// collector off stops the log without screenshot work.
class ActionCollector : public content::WebContentsObserver {
 public:
  explicit ActionCollector(content::WebContents* contents) { Observe(contents); }

  void DidGetUserInteraction(const blink::WebInputEvent& event) override {
    if (!ActionCollectorEnabled() || !web_contents()) {
      return;
    }
    const char* kind = nullptr;
    switch (event.GetType()) {
      case blink::WebInputEvent::Type::kMouseDown:
      case blink::WebInputEvent::Type::kMouseUp:
        kind = "click";
        break;
      case blink::WebInputEvent::Type::kRawKeyDown:
      case blink::WebInputEvent::Type::kKeyDown:
        kind = "key";
        break;
      case blink::WebInputEvent::Type::kGestureScrollBegin:
      case blink::WebInputEvent::Type::kGestureScrollUpdate:
      case blink::WebInputEvent::Type::kMouseWheel:
        kind = "scroll";
        break;
      default:
        return;
    }
    auto* profile =
        Profile::FromBrowserContext(web_contents()->GetBrowserContext());
    const base::FilePath dir = ActionLogDir(profile);
    if (!EnsureDir(dir)) {
      return;
    }
    base::DictValue row;
    row.Set("kind", kind);
    row.Set("t", Stamp());
    row.Set("url", web_contents()->GetVisibleURL().spec());
    std::string json;
    if (!base::JSONWriter::Write(base::Value(std::move(row)), &json)) {
      return;
    }
    json.push_back('\n');
    base::AppendToFile(dir.AppendASCII("actions.jsonl"), json);
  }
};

class TabWatch : public TabStripModelObserver {
 public:
  explicit TabWatch(BrowserWindowInterface* browser) {
    model_ = browser ? browser->GetTabStripModel() : nullptr;
    if (!model_) {
      return;
    }
    model_->AddObserver(this);
    for (int i = 0; i < model_->count(); ++i) {
      Watch(model_->GetWebContentsAt(i));
    }
  }

  ~TabWatch() override {
    collectors_.clear();
    if (model_) {
      model_->RemoveObserver(this);
      model_ = nullptr;
    }
  }

  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override {
    (void)tab_strip_model;
    (void)selection;
    // Each Get*() is a std::get on the delta variant and aborts on the wrong
    // alternative (build is -fno-exceptions). Branch on type() first; a close
    // arrives as kRemoved/kReplaced, not kInserted.
    switch (change.type()) {
      case TabStripModelChange::kInserted:
        for (const auto& added : change.GetInsert()->contents) {
          Watch(added.contents);
        }
        break;
      case TabStripModelChange::kRemoved:
        for (const auto& gone : change.GetRemove()->contents) {
          collectors_.erase(gone.contents.get());
        }
        break;
      case TabStripModelChange::kReplaced: {
        const auto* replace = change.GetReplace();
        collectors_.erase(replace->old_contents.get());
        Watch(replace->new_contents);
        break;
      }
      case TabStripModelChange::kMoved:
      case TabStripModelChange::kSelectionOnly:
        break;
    }
  }

 private:
  void Watch(content::WebContents* contents) {
    if (!contents || collectors_.contains(contents)) {
      return;
    }
    collectors_[contents] = std::make_unique<ActionCollector>(contents);
  }

  raw_ptr<TabStripModel> model_ = nullptr;
  std::map<content::WebContents*, std::unique_ptr<ActionCollector>> collectors_;
};

std::map<BrowserWindowInterface*, std::unique_ptr<TabWatch>>& Watches() {
  static base::NoDestructor<
      std::map<BrowserWindowInterface*, std::unique_ptr<TabWatch>>>
      watches;
  return *watches;
}

}  // namespace

void RegisterShellLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kAmbientEffectsEnabledPref, true);
  registry->RegisterBooleanPref(kAgentSpriteEnabledPref, true);
  registry->RegisterBooleanPref(kAgentCursorFloatEnabledPref, true);
  registry->RegisterBooleanPref(kTaskRingSpinEnabledPref, true);
  registry->RegisterBooleanPref(kActionCollectorEnabledPref, false);
  registry->RegisterBooleanPref(kGlassFrameEnabledPref, true);
  // Off, and never starts a model download.
  registry->RegisterBooleanPref(kOnDeviceAiEnabledPref, false);
  registry->RegisterBooleanPref(kAccountSignedInPref, false);
  registry->RegisterStringPref(kAccountUserIdPref, std::string());
  registry->RegisterStringPref(kAccountNamePref, std::string());
  registry->RegisterStringPref(kAccountEmailPref, std::string());
  registry->RegisterStringPref(kAccountAvatarUrlPref, std::string());
  registry->RegisterStringPref(kAccountAvatarDataPref, std::string());
  registry->RegisterStringPref(kAccountPlanPref, std::string());
  registry->RegisterStringPref(kAccountTokenEncryptedPref, std::string());
  registry->RegisterBooleanPref(kSyncBookmarksEnabledPref, true);
  registry->RegisterBooleanPref(kSyncHistoryEnabledPref, true);
  registry->RegisterBooleanPref(kSyncReadingListEnabledPref, true);
  registry->RegisterBooleanPref(kSyncSettingsEnabledPref, true);
  registry->RegisterBooleanPref(kSyncExtensionsEnabledPref, true);
  registry->RegisterStringPref(kSyncLastSyncedAtPref, std::string());
  registry->RegisterStringPref(kSyncLastErrorPref, std::string());
  registry->RegisterStringPref(kSyncCountsJsonPref, "{}");
  registry->RegisterBooleanPref(kUpdateAvailablePref, false);
  registry->RegisterStringPref(kUpdatePromptedVersionPref, std::string());
  registry->RegisterBooleanPref(kOnboardingCompletedPref, false);
  registry->RegisterListPref(kSpaceOrderPref);
}

void RegisterShellProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterListPref(kClosedSpacesPref);
  registry->RegisterBooleanPref(kAccountSignedInPref, false);
  registry->RegisterStringPref(kAccountUserIdPref, std::string());
  registry->RegisterStringPref(kAccountLastUserIdPref, std::string());
  registry->RegisterStringPref(kAccountNamePref, std::string());
  registry->RegisterStringPref(kAccountEmailPref, std::string());
  registry->RegisterStringPref(kAccountAvatarUrlPref, std::string());
  registry->RegisterStringPref(kAccountAvatarDataPref, std::string());
  registry->RegisterStringPref(kAccountPlanPref, std::string());
  registry->RegisterStringPref(kAccountTokenEncryptedPref, std::string());
  registry->RegisterBooleanPref(kSyncBookmarksEnabledPref, true);
  registry->RegisterBooleanPref(kSyncHistoryEnabledPref, true);
  registry->RegisterBooleanPref(kSyncReadingListEnabledPref, true);
  registry->RegisterBooleanPref(kSyncSettingsEnabledPref, true);
  registry->RegisterBooleanPref(kSyncExtensionsEnabledPref, true);
  registry->RegisterStringPref(kSyncLastSyncedAtPref, std::string());
  registry->RegisterStringPref(kSyncLastErrorPref, std::string());
  registry->RegisterStringPref(kSyncCountsJsonPref, "{}");
  registry->RegisterStringPref(kAiAsrModelPref, "local:sensevoice-int8");
  registry->RegisterStringPref(kAiTranslateModelPref, std::string());
  registry->RegisterStringPref(kAiVisionModelPref, std::string());
  registry->RegisterStringPref(kAiChatModelPref, std::string());
  registry->RegisterBooleanPref(kTotpRequireTouchIdPref, true);
  registry->RegisterBooleanPref(kTotpCloudSyncEnabledPref, true);
  registry->RegisterBooleanPref(kTotpAllowAgentAutofillPref, true);
  registry->RegisterBooleanPref(kTotpAllowAgentReadCodePref, false);
  registry->RegisterStringPref(kNtpWallpaperJsonPref, std::string());
  registry->RegisterIntegerPref(kNtpDimPref, 18);
  registry->RegisterIntegerPref(kNtpBlurPref, 0);
  registry->RegisterBooleanPref(kNtpMinimalModePref, false);
  registry->RegisterBooleanPref(kNtpShowClockPref, true);
  registry->RegisterBooleanPref(kNtpDailyWallpaperPref, false);
  registry->RegisterStringPref(kNtpDailyLastDatePref, std::string());
  registry->RegisterStringPref(kNtpConfigJsonPref, "{}");
  registry->RegisterStringPref(kNtpSitesJsonPref, std::string());
  registry->RegisterStringPref(kNtpPendingActionJsonPref, std::string());
}

bool AmbientEffectsEnabled() {
  return true;
}

void SetAmbientEffectsEnabled(bool enabled) {
  SetLocalBool(kAmbientEffectsEnabledPref, enabled);
}

bool AgentSpriteEnabled() {
  return LocalBool(kAgentSpriteEnabledPref);
}

void SetAgentSpriteEnabled(bool enabled) {
  SetLocalBool(kAgentSpriteEnabledPref, enabled);
}

bool AgentCursorFloatEnabled() {
  return true;
}

void SetAgentCursorFloatEnabled(bool enabled) {
  SetLocalBool(kAgentCursorFloatEnabledPref, enabled);
}

bool TaskRingSpinEnabled() {
  return true;
}

void SetTaskRingSpinEnabled(bool enabled) {
  SetLocalBool(kTaskRingSpinEnabledPref, enabled);
}

bool ActionCollectorEnabled() {
  return LocalBool(kActionCollectorEnabledPref);
}

void SetActionCollectorEnabled(bool enabled) {
  SetLocalBool(kActionCollectorEnabledPref, enabled);
}

bool GlassFrameEnabled() {
  return LocalBool(kGlassFrameEnabledPref);
}

void SetGlassFrameEnabled(bool enabled) {
  SetLocalBool(kGlassFrameEnabledPref, enabled);
}

bool OnDeviceAiEnabled() {
  return LocalBool(kOnDeviceAiEnabledPref);
}

void EnsureProfileAccountMigrated(Profile* profile) {
  if (!profile) {
    return;
  }
  Profile* resolved = profile->GetOriginalProfile();
  if (!resolved || resolved->IsGuestSession() || resolved->IsSystemProfile()) {
    return;
  }
  PrefService* prof_prefs = resolved->GetPrefs();
  if (!prof_prefs || !prof_prefs->FindPreference(kAccountSignedInPref)) {
    return;
  }
  if (resolved->GetPath().BaseName().AsUTF8Unsafe() != "Default") {
    return;
  }
  PrefService* local = LocalState();
  if (!local || !local->FindPreference(kAccountSignedInPref)) {
    return;
  }
  const bool legacy_signed_in = local->GetBoolean(kAccountSignedInPref);
  const std::string legacy_uid = local->GetString(kAccountUserIdPref);
  const std::string legacy_token = local->GetString(kAccountTokenEncryptedPref);
  const std::string legacy_synced_at = local->GetString(kSyncLastSyncedAtPref);
  const bool has_legacy_account =
      legacy_signed_in || !legacy_uid.empty() || !legacy_token.empty() ||
      !legacy_synced_at.empty();
  if (!has_legacy_account) {
    return;
  }
  if (!prof_prefs->GetBoolean(kAccountSignedInPref) &&
      prof_prefs->GetString(kAccountUserIdPref).empty() &&
      prof_prefs->GetString(kAccountLastUserIdPref).empty()) {
    prof_prefs->SetBoolean(kAccountSignedInPref, legacy_signed_in);
    prof_prefs->SetString(kAccountUserIdPref, legacy_uid);
    if (!legacy_uid.empty()) {
      prof_prefs->SetString(kAccountLastUserIdPref, legacy_uid);
    }
    prof_prefs->SetString(kAccountNamePref, local->GetString(kAccountNamePref));
    prof_prefs->SetString(kAccountEmailPref,
                          local->GetString(kAccountEmailPref));
    prof_prefs->SetString(kAccountAvatarUrlPref,
                          local->GetString(kAccountAvatarUrlPref));
    prof_prefs->SetString(kAccountAvatarDataPref,
                          local->GetString(kAccountAvatarDataPref));
    prof_prefs->SetString(kAccountPlanPref, local->GetString(kAccountPlanPref));
    prof_prefs->SetString(kAccountTokenEncryptedPref, legacy_token);
    prof_prefs->SetBoolean(kSyncBookmarksEnabledPref,
                           local->GetBoolean(kSyncBookmarksEnabledPref));
    prof_prefs->SetBoolean(kSyncHistoryEnabledPref,
                           local->GetBoolean(kSyncHistoryEnabledPref));
    prof_prefs->SetBoolean(kSyncReadingListEnabledPref,
                           local->GetBoolean(kSyncReadingListEnabledPref));
    prof_prefs->SetBoolean(kSyncSettingsEnabledPref,
                           local->GetBoolean(kSyncSettingsEnabledPref));
    prof_prefs->SetBoolean(kSyncExtensionsEnabledPref,
                           local->GetBoolean(kSyncExtensionsEnabledPref));
    prof_prefs->SetString(kSyncLastSyncedAtPref, legacy_synced_at);
    prof_prefs->SetString(kSyncLastErrorPref,
                          local->GetString(kSyncLastErrorPref));
    prof_prefs->SetString(kSyncCountsJsonPref,
                          local->GetString(kSyncCountsJsonPref));
  }
  local->ClearPref(kAccountSignedInPref);
  local->ClearPref(kAccountUserIdPref);
  local->ClearPref(kAccountNamePref);
  local->ClearPref(kAccountEmailPref);
  local->ClearPref(kAccountAvatarUrlPref);
  local->ClearPref(kAccountAvatarDataPref);
  local->ClearPref(kAccountPlanPref);
  local->ClearPref(kAccountTokenEncryptedPref);
  local->ClearPref(kSyncBookmarksEnabledPref);
  local->ClearPref(kSyncHistoryEnabledPref);
  local->ClearPref(kSyncReadingListEnabledPref);
  local->ClearPref(kSyncSettingsEnabledPref);
  local->ClearPref(kSyncExtensionsEnabledPref);
  local->ClearPref(kSyncLastSyncedAtPref);
  local->ClearPref(kSyncLastErrorPref);
  local->ClearPref(kSyncCountsJsonPref);
}

bool AccountSignedIn(Profile* profile) {
  if (!profile) {
    return false;
  }
  Profile* resolved = profile->GetOriginalProfile();
  if (!resolved) {
    return false;
  }
  EnsureProfileAccountMigrated(resolved);
  PrefService* prefs = resolved->GetPrefs();
  return prefs && prefs->FindPreference(kAccountSignedInPref) &&
         prefs->GetBoolean(kAccountSignedInPref);
}

void SetAccountSignedIn(Profile* profile, bool signed_in) {
  if (!profile) {
    return;
  }
  Profile* resolved = profile->GetOriginalProfile();
  if (!resolved) {
    return;
  }
  EnsureProfileAccountMigrated(resolved);
  if (PrefService* prefs = resolved->GetPrefs();
      prefs && prefs->FindPreference(kAccountSignedInPref)) {
    prefs->SetBoolean(kAccountSignedInPref, signed_in);
  }
}

bool OnboardingCompleted() {
  return LocalBool(kOnboardingCompletedPref);
}

void SetOnboardingCompleted(bool completed) {
  SetLocalBool(kOnboardingCompletedPref, completed);
}

bool LocalUpdateAvailable() {
  // The startup check writes this pref. getBrowserVersion must not wait on
  // the network, so this stays a plain read.
  return LocalBool(kUpdateAvailablePref);
}

void WatchBrowserActions(BrowserWindowInterface* browser) {
  if (!browser || Watches().contains(browser)) {
    return;
  }
  Watches()[browser] = std::make_unique<TabWatch>(browser);
}

void UnwatchBrowserActions(BrowserWindowInterface* browser) {
  Watches().erase(browser);
}

base::FilePath LibraryDirectory(Profile* profile) {
  if (!profile) {
    return {};
  }
  return profile->GetPath().AppendASCII("Browseokay Library");
}

bool SaveTextToLibrary(Profile* profile, const std::string& text) {
  const base::FilePath dir = LibraryDirectory(profile);
  if (!EnsureDir(dir)) {
    return false;
  }
  return base::WriteFile(dir.AppendASCII("text-" + Stamp() + ".txt"), text);
}

bool SavePageToLibrary(Profile* profile,
                       const std::string& url,
                       const std::string& title) {
  const base::FilePath dir = LibraryDirectory(profile);
  if (!EnsureDir(dir) || url.empty()) {
    return false;
  }
  base::DictValue page;
  page.Set("kind", "page");
  page.Set("url", url);
  page.Set("title", title);
  std::string json;
  if (!base::JSONWriter::Write(base::Value(std::move(page)), &json)) {
    return false;
  }
  return base::WriteFile(dir.AppendASCII("page-" + Stamp() + ".json"), json);
}

bool SaveImageBytesToLibrary(Profile* profile,
                             const std::string& name,
                             base::span<const uint8_t> bytes) {
  const base::FilePath dir = LibraryDirectory(profile);
  if (!EnsureDir(dir) || bytes.empty()) {
    return false;
  }
  std::string file_name = name.empty() ? "image-" + Stamp() + ".png" : name;
  return base::WriteFile(dir.AppendASCII(file_name), bytes);
}

std::string RewriteBrowseokayUrl(GURL* url) {
  if (!url || !url->SchemeIs("browseokay")) {
    return {};
  }
  const std::string host(url->host());
  // In-browser equivalent of a launch protocol. ego:// is intentionally
  // not registered and not rewritten.
  if (host == "settings") {
    *url = GURL("chrome://settings/system");
    return "settings";
  }
  if (host == "auth") {
    *url = GURL("chrome://settings/people");
    return "auth";
  }
  if (host == "spaces") {
    *url = GURL("chrome://newtab");
    return "spaces";
  }
  if (host == "library") {
    *url = GURL("chrome://newtab");
    return "library";
  }
  *url = GURL("chrome://newtab");
  return "newtab";
}

}  // namespace browseokay
