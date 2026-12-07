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
}

void RegisterShellProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterListPref(kClosedSpacesPref);
}

bool AmbientEffectsEnabled() {
  return LocalBool(kAmbientEffectsEnabledPref);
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
  return LocalBool(kAgentCursorFloatEnabledPref);
}

void SetAgentCursorFloatEnabled(bool enabled) {
  SetLocalBool(kAgentCursorFloatEnabledPref, enabled);
}

bool TaskRingSpinEnabled() {
  return LocalBool(kTaskRingSpinEnabledPref);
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

bool AccountSignedIn() {
  return LocalBool(kAccountSignedInPref);
}

void SetAccountSignedIn(bool signed_in) {
  SetLocalBool(kAccountSignedInPref, signed_in);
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
