// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/spaces_ui.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "base/scoped_observation.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/migration/browser_data_migrator.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/migrate_dialog.h"
#include "chrome/browser/browseokay/ui/space_overlay_view.h"
#include "chrome/browser/browseokay/update/update_check.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/browseokay_spaces_resources.h"
#include "chrome/grit/browseokay_spaces_resources_map.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "ui/base/base_window.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/webui/webui_util.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

constexpr base::TimeDelta kThumbRefreshInterval = base::Seconds(3);

std::string StringArg(const base::ListValue& args, size_t index) {
  if (index < args.size() && args[index].is_string()) {
    return args[index].GetString();
  }
  return {};
}

int IntArg(const base::ListValue& args, size_t index) {
  if (index < args.size() && args[index].is_int()) {
    return args[index].GetInt();
  }
  return 0;
}

bool BoolArg(const base::ListValue& args, size_t index) {
  return index < args.size() && args[index].is_bool() && args[index].GetBool();
}

std::string CleanProfileName(const std::string& raw) {
  if (!raw.empty() && raw != "Person 1" && raw != "Your Chrome" &&
      raw != "Your Chromium" && raw != "您的 Chromium" &&
      raw != "您的 Browseokay") {
    return raw;
  }
  return "默认资料";
}

struct ProfileMetaInfo {
  std::string id = "Default";
  std::string name = "默认资料";
  int color_index = 0;
  int profile_count = 1;
};

ProfileMetaInfo ResolveProfileMeta(Profile* profile) {
  ProfileMetaInfo meta;
  if (!profile) {
    return meta;
  }
  Profile* orig = profile->GetOriginalProfile();
  meta.id = orig->GetPath().BaseName().AsUTF8Unsafe();
  meta.name = CleanProfileName(meta.id == "Default" ? "" : meta.id);
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    return meta;
  }
  ProfileAttributesStorage& storage =
      g_browser_process->profile_manager()->GetProfileAttributesStorage();
  const auto entries = storage.GetAllProfilesAttributesSortedByNameWithCheck();
  int count = 0;
  int idx = 0;
  for (ProfileAttributesEntry* entry : entries) {
    if (!entry) {
      continue;
    }
    ++count;
    if (entry->GetPath() == orig->GetPath()) {
      meta.name = CleanProfileName(base::UTF16ToUTF8(entry->GetName()));
      meta.color_index = idx % 6;
    }
    ++idx;
  }
  if (count > 0) {
    meta.profile_count = count;
  }
  return meta;
}

class SpacesMessageHandler : public content::WebUIMessageHandler,
                             public content::WebContentsObserver {
 public:
  SpacesMessageHandler() = default;
  ~SpacesMessageHandler() override = default;

  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "spacesReady",
        base::BindRepeating(&SpacesMessageHandler::HandleSpacesReady,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "prepareNewSpace",
        base::BindRepeating(&SpacesMessageHandler::HandlePrepareNewSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "commitNewSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleCommitNewSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "createSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleCreateSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "prepareSpace",
        base::BindRepeating(&SpacesMessageHandler::HandlePrepareSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleOpenSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "swapSpaceInPlace",
        base::BindRepeating(&SpacesMessageHandler::HandleSwapSpaceInPlace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "createSpaceInPlace",
        base::BindRepeating(&SpacesMessageHandler::HandleCreateSpaceInPlace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "toggleAgentPanel",
        base::BindRepeating(&SpacesMessageHandler::HandleToggleAgentPanel,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "closeSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleCloseSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "pinSpace",
        base::BindRepeating(&SpacesMessageHandler::HandlePinSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "duplicateSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleDuplicateSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "renameSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleRenameSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "reorderSpaces",
        base::BindRepeating(&SpacesMessageHandler::HandleReorderSpaces,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "toggleDetachedSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleToggleDetachedSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "focusProfileWindow",
        base::BindRepeating(&SpacesMessageHandler::HandleFocusProfileWindow,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "closeSpaces",
        base::BindRepeating(&SpacesMessageHandler::HandleCloseSpaces,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "closeOtherSpaces",
        base::BindRepeating(&SpacesMessageHandler::HandleCloseOtherSpaces,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "undoCloseSpaces",
        base::BindRepeating(&SpacesMessageHandler::HandleUndoCloseSpaces,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "moveTabToSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleMoveTabToSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "cycleSpace",
        base::BindRepeating(&SpacesMessageHandler::HandleCycleSpace,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openSettings",
        base::BindRepeating(&SpacesMessageHandler::HandleOpenSettings,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "hideSpaces",
        base::BindRepeating(&SpacesMessageHandler::HandleHideSpaces,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "requestThumbnails",
        base::BindRepeating(&SpacesMessageHandler::HandleRequestThumbnails,
                            base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override {
    if (BrowserWindowInterface* browser = GetBrowser()) {
      if (SpaceService* service = SpaceService::GetInstance()) {
        if (SpaceOverlayView* overlay = service->FindOverlayForBrowser(browser)) {
          overlay->OnSpacesWebUIDisallowed();
        }
      }
    }
    Observe(nullptr);
    spaces_subscription_ = {};
    thumb_timer_.Stop();
    weak_factory_.InvalidateWeakPtrs();
  }

  void OnColorProviderChanged() override {
    if (IsJavascriptAllowed()) {
      CallJavascriptFunction("window.onSpacesThemeChanged");
    }
  }

 private:
  BrowserWindowInterface* GetBrowser() {
    return webui::GetBrowserWindowInterface(web_ui()->GetWebContents());
  }

  void SendState() {
    if (!IsJavascriptAllowed()) {
      return;
    }
    SpaceService* service = SpaceService::GetInstance();
    BrowserWindowInterface* browser = GetBrowser();
    Space* current = browser ? service->FindSpaceByBrowser(browser) : nullptr;
    Profile* profile =
        browser ? browser->GetProfile() : Profile::FromWebUI(web_ui());
    const ProfileMetaInfo profile_meta = ResolveProfileMeta(profile);

    base::ListValue list;
    for (const SpaceCardSnapshot& card :
         service->SpaceCardSnapshotsForProfile(profile_meta.id)) {
      base::DictValue entry;
      entry.Set("id", card.id);
      entry.Set("name", card.name.empty() ? "Space" : card.name);
      entry.Set("status", static_cast<int>(card.task_status));
      entry.Set("ownership", card.ownership);
      entry.Set("userInControl", card.user_in_control);
      entry.Set("agentTaskState", card.agent_task_state);
      entry.Set("pinned", card.pinned);
      entry.Set("detached", card.detached);
      entry.Set("windowOpen", card.window_open);
      entry.Set("profileId", card.profile_id);
      entry.Set("profileName", CleanProfileName(card.profile_name));
      entry.Set("tabCount", card.tab_count);
      entry.Set("activeTitle", card.active_title);
      entry.Set("activeUrl", card.active_url);
      base::ListValue space_tabs;
      for (const SpaceTabSnapshot& tab : card.tabs) {
        base::DictValue td;
        td.Set("index", tab.index);
        td.Set("title", tab.title);
        td.Set("url", tab.url);
        td.Set("active", tab.active);
        space_tabs.Append(std::move(td));
      }
      entry.Set("tabs", std::move(space_tabs));
      const std::string thumb = service->GetCachedThumbnail(card.id);
      if (!thumb.empty()) {
        entry.Set("thumbnail", thumb);
      }
      list.Append(std::move(entry));
    }

    base::ListValue other_running;
    for (const OtherProfileRunningSummary& other :
         service->OtherProfilesRunningAgents(profile_meta.id)) {
      base::DictValue od;
      od.Set("profileId", other.profile_id);
      od.Set("profileName", CleanProfileName(other.profile_name));
      od.Set("runningCount", other.running_count);
      other_running.Append(std::move(od));
    }

    base::ListValue current_tabs;
    if (current && current->browser() &&
        current->browser()->GetTabStripModel()) {
      TabStripModel* model = current->browser()->GetTabStripModel();
      const int active_index = model->active_index();
      for (int i = 0; i < model->count(); ++i) {
        content::WebContents* wc = model->GetWebContentsAt(i);
        if (!wc) {
          continue;
        }
        base::DictValue tab;
        tab.Set("index", i);
        const std::string title = base::UTF16ToUTF8(wc->GetTitle());
        const std::string url = wc->GetVisibleURL().spec();
        tab.Set("title", title.empty() ? url : title);
        tab.Set("url", url);
        tab.Set("active", i == active_index);
        current_tabs.Append(std::move(tab));
      }
    }

    const UndoCloseInfo undo =
        service->GetUndoCloseInfoForProfile(profile_meta.id);

    base::DictValue state;
    state.Set("spaces", std::move(list));
    state.Set("currentSpaceId", current ? current->id() : 0);
    state.Set("currentProfileId", profile_meta.id);
    state.Set("currentProfileName", profile_meta.name);
    state.Set("currentProfileColorIndex", profile_meta.color_index);
    state.Set("profileCount", profile_meta.profile_count);
    state.Set("otherProfilesRunning", std::move(other_running));
    state.Set("currentTabs", std::move(current_tabs));
    state.Set("undoCount", undo.count);
    state.Set("undoLabel", undo.label);
    state.Set("undoToken", undo.token);
    CallJavascriptFunction("setSpacesState", state);
  }

  void RequestThumbnails() {
    if (!IsJavascriptAllowed()) {
      return;
    }
    SpaceService* service = SpaceService::GetInstance();
    BrowserWindowInterface* browser = GetBrowser();
    if (!browser || !service->IsSpacesManagerOpen(browser)) {
      thumb_timer_.Stop();
      return;
    }
    Profile* profile =
        browser ? browser->GetProfile() : Profile::FromWebUI(web_ui());
    const ProfileMetaInfo profile_meta = ResolveProfileMeta(profile);
    size_t captured = 0;
    for (const SpaceCardSnapshot& card :
         service->SpaceCardSnapshotsForProfile(profile_meta.id)) {
      if (!card.window_open || captured >= 16) {
        continue;
      }
      ++captured;
      service->CaptureWindowThumbnail(
          card.id, nullptr,
          base::BindOnce(&SpacesMessageHandler::OnThumbnailCaptured,
                         weak_factory_.GetWeakPtr(), card.id));
    }
  }

  void HandleRequestThumbnails(const base::ListValue&) {
    if (!IsJavascriptAllowed()) {
      return;
    }
    RequestThumbnails();
    BrowserWindowInterface* browser = GetBrowser();
    if (browser &&
        SpaceService::GetInstance()->IsSpacesManagerOpen(browser) &&
        !thumb_timer_.IsRunning()) {
      thumb_timer_.Start(FROM_HERE, kThumbRefreshInterval, this,
                         &SpacesMessageHandler::RequestThumbnails);
    }
  }

  void OnThumbnailCaptured(int space_id, const std::string& data_url) {
    if (!IsJavascriptAllowed() || data_url.empty()) {
      return;
    }
    CallJavascriptFunction("setSpaceThumbnail", base::Value(space_id),
                           base::Value(data_url));
  }

  void HandleSpacesReady(const base::ListValue&) {
    AllowJavascript();
    Observe(web_ui()->GetWebContents());
    CallJavascriptFunction("window.onSpacesThemeChanged");
    spaces_subscription_ =
        SpaceService::GetInstance()->RegisterSpacesChangedCallback(
            base::BindRepeating(&SpacesMessageHandler::SendState,
                                weak_factory_.GetWeakPtr()));
    SendState();
    if (BrowserWindowInterface* browser = GetBrowser()) {
      if (SpaceOverlayView* overlay =
              SpaceService::GetInstance()->FindOverlayForBrowser(browser)) {
        overlay->OnSpacesWebUIReady();
        if (overlay->spaces_manager_visible()) {
          RequestThumbnails();
          thumb_timer_.Start(FROM_HERE, kThumbRefreshInterval, this,
                             &SpacesMessageHandler::RequestThumbnails);
          overlay->FocusSpacesWebContents();
          overlay->NotifyOverviewShown();
        }
      }
    }
  }

  void HandlePrepareNewSpace(const base::ListValue& args) {
    const std::string profile_id = StringArg(args, 0);
    SpaceService::GetInstance()->PrepareNewUserSpace(
        GetBrowser(), profile_id.empty()
                          ? std::nullopt
                          : std::optional<std::string>(profile_id));
  }

  void HandleCommitNewSpace(const base::ListValue&) {
    SpaceService::GetInstance()->CommitNewUserSpace(GetBrowser());
  }

  void HandleCreateSpace(const base::ListValue& args) {
    BrowserWindowInterface* browser = GetBrowser();
    const std::string profile_id = StringArg(args, 0);
    SpaceService::GetInstance()->CreateUserSpaceFrom(
        browser, profile_id.empty() ? std::nullopt
                                    : std::optional<std::string>(profile_id));
  }

  void HandlePrepareSpace(const base::ListValue& args) {
    const int id = IntArg(args, 0);
    if (id > 0) {
      SpaceService::GetInstance()->PrepareSpaceSwitch(GetBrowser(), id);
    }
  }

  void HandleOpenSpace(const base::ListValue& args) {
    const int id = IntArg(args, 0);
    BrowserWindowInterface* browser = GetBrowser();
    if (id > 0) {
      SpaceService::GetInstance()->SwitchToSpaceFrom(browser, id);
    } else if (browser) {
      SpaceService::GetInstance()->HideSpacesManager(browser);
    }
  }

  void HandleSwapSpaceInPlace(const base::ListValue& args) {
    const int id = IntArg(args, 0);
    BrowserWindowInterface* browser = GetBrowser();
    if (id > 0) {
      SpaceService::GetInstance()->SwitchSpaceInPlace(browser, id);
    }
  }

  void HandleCreateSpaceInPlace(const base::ListValue& args) {
    const std::string profile_id = StringArg(args, 0);
    SpaceService::GetInstance()->CreateUserSpaceInPlace(
        GetBrowser(), profile_id.empty()
                          ? std::nullopt
                          : std::optional<std::string>(profile_id));
  }

  void HandleToggleAgentPanel(const base::ListValue&) {
    if (BrowserWindowInterface* browser = GetBrowser()) {
      browseokay::ToggleGlobalAgentPanel(browser);
    }
  }

  void HandleCloseSpace(const base::ListValue& args) {
    const int id = IntArg(args, 0);
    if (id > 0) {
      SpaceService::GetInstance()->CloseSpaceWithUndo(id);
    }
  }

  void HandlePinSpace(const base::ListValue& args) {
    if (args.size() >= 2 && IntArg(args, 0) > 0) {
      SpaceService::GetInstance()->SetPinned(IntArg(args, 0), BoolArg(args, 1));
    }
  }

  void HandleDuplicateSpace(const base::ListValue& args) {
    const int id = IntArg(args, 0);
    if (id > 0) {
      SpaceService::GetInstance()->DuplicateSpace(GetBrowser(), id);
    }
  }

  void HandleRenameSpace(const base::ListValue& args) {
    if (args.size() >= 2 && IntArg(args, 0) > 0) {
      SpaceService::GetInstance()->RenameSpace(IntArg(args, 0),
                                               StringArg(args, 1));
    }
  }

  void HandleToggleDetachedSpace(const base::ListValue& args) {
    const int space_id = IntArg(args, 0);
    if (space_id > 0) {
      SpaceService::GetInstance()->ToggleSpaceDetached(GetBrowser(), space_id);
    }
  }

  void HandleFocusProfileWindow(const base::ListValue& args) {
    const std::string profile_id = StringArg(args, 0);
    if (!profile_id.empty()) {
      SpaceService::GetInstance()->HideSpacesManager(GetBrowser(),
                                                     /*animate=*/false);
      SpaceService::GetInstance()->FocusProfileWindow(profile_id);
    }
  }

  void HandleReorderSpaces(const base::ListValue& args) {
    if (args.empty() || !args[0].is_list()) {
      return;
    }
    std::vector<int> ids;
    for (const base::Value& val : args[0].GetList()) {
      if (val.is_int() && val.GetInt() > 0) {
        ids.push_back(val.GetInt());
      }
    }
    SpaceService::GetInstance()->ReorderSpaces(ids);
  }

  void HandleCloseSpaces(const base::ListValue& args) {
    // false：关掉普通空间，留下当前这扇。固定空间在 CloseSpaces 里排除。
    SpaceService::GetInstance()->CloseSpaces(BoolArg(args, 0), GetBrowser());
  }

  void HandleCloseOtherSpaces(const base::ListValue& args) {
    const int keep_id = IntArg(args, 0);
    if (keep_id > 0) {
      SpaceService::GetInstance()->CloseOtherSpaces(GetBrowser(), keep_id);
    }
  }

  void HandleUndoCloseSpaces(const base::ListValue&) {
    SpaceService::GetInstance()->UndoLastCloseSpaces(GetBrowser());
  }

  void HandleMoveTabToSpace(const base::ListValue& args) {
    if (args.size() < 3) {
      return;
    }
    const int source_space_id = IntArg(args, 0);
    const int tab_index = IntArg(args, 1);
    const int target_space_id = IntArg(args, 2);
    if (tab_index < 0 || target_space_id <= 0) {
      return;
    }
    SpaceService::GetInstance()->MoveTabsToSpace(
        GetBrowser(), source_space_id, {tab_index}, target_space_id);
  }

  void HandleCycleSpace(const base::ListValue&) {
    SpaceService::GetInstance()->CycleSpace(GetBrowser());
  }

  void HandleOpenSettings(const base::ListValue&) {
    BrowserWindowInterface* browser = GetBrowser();
    if (!browser) {
      return;
    }
    SpaceService::GetInstance()->HideSpacesManager(browser);
    NavigateParams params(browser, GURL("chrome://settings/system"),
                          ui::PAGE_TRANSITION_LINK);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  }

  void HandleHideSpaces(const base::ListValue&) {
    if (BrowserWindowInterface* browser = GetBrowser()) {
      SpaceService::GetInstance()->HideSpacesManager(browser);
    }
  }

  base::CallbackListSubscription spaces_subscription_;
  base::RepeatingTimer thumb_timer_;
  base::WeakPtrFactory<SpacesMessageHandler> weak_factory_{this};
};

class MigrateMessageHandler : public content::WebUIMessageHandler,
                              public BrowseokayAccountService::Observer {
 public:
  MigrateMessageHandler() = default;
  ~MigrateMessageHandler() override = default;

  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "discoverBrowsers",
        base::BindRepeating(&MigrateMessageHandler::HandleDiscoverBrowsers,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "importBrowserData",
        base::BindRepeating(&MigrateMessageHandler::HandleImportBrowserData,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "exportBrowserData",
        base::BindRepeating(&MigrateMessageHandler::HandleExportBrowserData,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "finishOnboarding",
        base::BindRepeating(&MigrateMessageHandler::HandleFinishOnboarding,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "closeMigrateDialog",
        base::BindRepeating(&MigrateMessageHandler::HandleCloseMigrateDialog,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "getAccountState",
        base::BindRepeating(&MigrateMessageHandler::HandleGetAccountState,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "startAccountSignIn",
        base::BindRepeating(&MigrateMessageHandler::HandleStartAccountSignIn,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "getMigrateCliStatus",
        base::BindRepeating(&MigrateMessageHandler::HandleGetMigrateCliStatus,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "installMigrateCli",
        base::BindRepeating(&MigrateMessageHandler::HandleInstallMigrateCli,
                            base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override {
    account_observation_.Reset();
    weak_factory_.InvalidateWeakPtrs();
  }

  void OnAccountChanged(const AccountState& state) override {
    if (!IsJavascriptAllowed()) {
      return;
    }
    Profile* prof = Profile::FromWebUI(web_ui());
    if (prof && !state.profile_id.empty() &&
        state.profile_id !=
            prof->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe()) {
      return;
    }
    CallJavascriptFunction("window.onMigrateAccountState", state.ToDict());
  }

 private:
  void HandleGetAccountState(const base::ListValue&) {
    AllowJavascript();
    Profile* prof = Profile::FromWebUI(web_ui());
    auto* service = BrowseokayAccountService::GetInstance();
    if (!account_observation_.IsObservingSource(service)) {
      account_observation_.Observe(service);
    }
    service->RefreshSession(prof);
    CallJavascriptFunction("window.onMigrateAccountState",
                           service->GetState(prof).ToDict());
  }

  void HandleStartAccountSignIn(const base::ListValue&) {
    Profile* profile = Profile::FromWebUI(web_ui());
    base::WeakPtr<Profile> weak_profile =
        profile ? profile->GetWeakPtr() : base::WeakPtr<Profile>();
    SetOnboardingCompleted(true);
    CloseMigrateDialog();
    content::GetUIThreadTaskRunner({})->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<Profile> prof) {
              BrowseokayAccountService::GetInstance()->StartSignIn(prof.get());
            },
            std::move(weak_profile)));
  }
  void HandleDiscoverBrowsers(const base::ListValue&) {
    AllowJavascript();
    DiscoverSourceBrowsersAsync(
        base::BindOnce(&MigrateMessageHandler::OnBrowsersDiscovered,
                       weak_factory_.GetWeakPtr()));
  }

  void OnBrowsersDiscovered(std::vector<DiscoveredBrowser> items) {
    if (!IsJavascriptAllowed()) {
      return;
    }
    base::ListValue list;
    for (const auto& item : items) {
      base::DictValue d;
      d.Set("id", item.id);
      d.Set("browserName", item.browser_name);
      d.Set("profileName", item.profile_name);
      d.Set("profileDir", item.profile_dir);
      d.Set("keychainService", item.keychain_service);
      d.Set("keychainAccount", item.keychain_account);
      d.Set("kind", item.kind);
      d.Set("hasCookies", item.has_cookies);
      d.Set("hasBookmarks", item.has_bookmarks);
      d.Set("hasHistory", item.has_history);
      list.Append(std::move(d));
    }
    CallJavascriptFunction("window.onBrowsersDiscovered", list);
  }

  void HandleImportBrowserData(const base::ListValue& args) {
    AllowJavascript();
    if (args.empty() || !args[0].is_dict()) {
      return;
    }
    const base::DictValue& dict = args[0].GetDict();
    ImportOptions opts;
    if (const std::string* s = dict.FindString("browserName")) {
      opts.browser_name = *s;
    }
    if (const std::string* s = dict.FindString("profileDir")) {
      opts.profile_dir = *s;
    }
    if (const std::string* s = dict.FindString("kind")) {
      opts.kind = *s;
    }
    if (const std::string* s = dict.FindString("keychainService")) {
      opts.keychain_service = *s;
    }
    if (const std::string* s = dict.FindString("keychainAccount")) {
      opts.keychain_account = *s;
    }
    opts.import_cookies = dict.FindBool("importCookies").value_or(true);
    opts.import_bookmarks = dict.FindBool("importBookmarks").value_or(true);
    opts.import_history = dict.FindBool("importHistory").value_or(false);
    if (const std::string* s = dict.FindString("testPassphrase")) {
      opts.test_passphrase = *s;
    }

    Profile* profile = Profile::FromWebUI(web_ui());
    ImportBrowserData(
        profile, std::move(opts),
        base::BindOnce(&MigrateMessageHandler::OnImportFinished,
                       weak_factory_.GetWeakPtr()));
  }

  void OnImportFinished(ImportResult result) {
    if (!IsJavascriptAllowed()) {
      return;
    }
    base::DictValue d;
    d.Set("ok", result.ok);
    d.Set("keychainDenied", result.keychain_denied);
    d.Set("cookiesImported", result.cookies_imported);
    d.Set("cookiesFailed", result.cookies_failed);
    d.Set("bookmarksImported", result.bookmarks_imported);
    d.Set("historyImported", result.history_imported);
    d.Set("error", result.error);
    CallJavascriptFunction("window.onImportBrowserDataResult", d);
  }

  void HandleExportBrowserData(const base::ListValue& args) {
    AllowJavascript();
    ExportOptions opts;
    if (!args.empty() && args[0].is_dict()) {
      const base::DictValue& dict = args[0].GetDict();
      opts.include_bookmarks =
          dict.FindBool("includeBookmarks").value_or(true);
      opts.include_settings = dict.FindBool("includeSettings").value_or(true);
      opts.include_cookies = dict.FindBool("includeCookies").value_or(false);
      if (const std::string* s = dict.FindString("targetDir")) {
        opts.target_dir = *s;
      }
    }
    Profile* profile = Profile::FromWebUI(web_ui());
    ExportProfileData(
        profile, std::move(opts),
        base::BindOnce(&MigrateMessageHandler::OnExportFinished,
                       weak_factory_.GetWeakPtr()));
  }

  void OnExportFinished(ExportResult result) {
    if (!IsJavascriptAllowed()) {
      return;
    }
    base::DictValue d;
    d.Set("ok", result.ok);
    d.Set("cancelled", result.cancelled);
    d.Set("bookmarksExported", result.bookmarks_exported);
    d.Set("cookiesExported", result.cookies_exported);
    d.Set("settingsExported", result.settings_exported);
    d.Set("outputDir", result.output_dir);
    d.Set("error", result.error);
    CallJavascriptFunction("window.onExportBrowserDataResult", d);
  }

  void HandleFinishOnboarding(const base::ListValue&) {
    SetOnboardingCompleted(true);
    if (CloseMigrateDialog()) {
      return;
    }
    if (content::WebContents* wc = web_ui()->GetWebContents()) {
      wc->GetController().LoadURL(GURL("chrome://newtab"), content::Referrer(),
                                  ui::PAGE_TRANSITION_LINK, std::string());
    }
  }

  void HandleCloseMigrateDialog(const base::ListValue& args) {
    HandleFinishOnboarding(args);
  }

  void HandleGetMigrateCliStatus(const base::ListValue&) {
    AllowJavascript();
    const CliInstallStatus status = GetCliInstallStatus();
    base::DictValue d;
    d.Set("installed", status.installed);
    d.Set("needsUpdate", status.needs_update);
    d.Set("linkPath", status.link_path);
    d.Set("targetPath", status.target_path);
    CallJavascriptFunction("window.onMigrateCliStatus", d);
  }

  void HandleInstallMigrateCli(const base::ListValue&) {
    AllowJavascript();
    InstallCliInPath(base::BindOnce(&MigrateMessageHandler::OnCliInstallFinished,
                                    weak_factory_.GetWeakPtr()));
  }

  void OnCliInstallFinished(CliInstallResult result) {
    if (!IsJavascriptAllowed()) {
      return;
    }
    const CliInstallStatus status = GetCliInstallStatus();
    base::DictValue d;
    d.Set("ok", result.ok);
    d.Set("canceled", result.canceled);
    d.Set("installed", status.installed);
    d.Set("needsUpdate", status.needs_update);
    d.Set("linkPath",
          result.link_path.empty() ? status.link_path : result.link_path);
    d.Set("targetPath",
          result.target_path.empty() ? status.target_path : result.target_path);
    d.Set("error", result.error);
    CallJavascriptFunction("window.onMigrateCliInstallResult", d);
  }

  base::ScopedObservation<BrowseokayAccountService,
                          BrowseokayAccountService::Observer>
      account_observation_{this};
  base::WeakPtrFactory<MigrateMessageHandler> weak_factory_{this};
};

}  // namespace

BrowseokaySpacesUIConfig::BrowseokaySpacesUIConfig()
    : DefaultWebUIConfig(content::kChromeUIScheme,
                         chrome::kChromeUIBrowseokaySpacesHost) {}

BrowseokaySpacesUI::BrowseokaySpacesUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      profile, chrome::kChromeUIBrowseokaySpacesHost);
  webui::SetupWebUIDataSource(source, kBrowseokaySpacesResources,
                              IDR_BROWSEOKAY_SPACES_INDEX_HTML);
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));
  web_ui->AddMessageHandler(std::make_unique<SpacesMessageHandler>());
  web_ui->AddMessageHandler(std::make_unique<MigrateMessageHandler>());
}

BrowseokaySpacesUI::~BrowseokaySpacesUI() = default;

}  // namespace browseokay
