// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/space/space_service.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/agent/ego_messages.h"
#include "chrome/browser/browseokay/download/space_download.h"
#include "chrome/browser/browseokay/handoff/user_control_tracker.h"
#include "chrome/browser/browseokay/snapshot/snapshot_builder.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_session_keys.h"
#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"
#include "chrome/browser/browseokay/ui/space_overlay_hooks.h"
#include "chrome/browser/browseokay/ui/space_overlay_view.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"
#include "components/sessions/core/session_id.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/mojom/window_show_state.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/views/view.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

base::DictValue MakeTabDescriptor(content::WebContents* contents,
                                  int index,
                                  bool active) {
  base::DictValue tab;
  tab.Set("index", index);
  if (contents) {
    tab.Set("url", contents->GetVisibleURL().spec());
    tab.Set("title", base::UTF16ToUTF8(contents->GetTitle()));
    scoped_refptr<content::DevToolsAgentHost> host =
        content::DevToolsAgentHost::GetOrCreateFor(contents);
    tab.Set("targetId", host ? host->GetId() : std::string());
  } else {
    tab.Set("url", "");
    tab.Set("title", "");
    tab.Set("targetId", "");
  }
  tab.Set("active", active);
  return tab;
}

std::string ProfileDisplayName(Profile* profile) {
  if (!profile || !g_browser_process || !g_browser_process->profile_manager()) {
    return std::string();
  }
  ProfileAttributesEntry* entry =
      g_browser_process->profile_manager()
          ->GetProfileAttributesStorage()
          .GetProfileAttributesWithPath(profile->GetPath());
  return entry ? base::UTF16ToUTF8(entry->GetName()) : std::string();
}

}  // namespace

// static
SpaceService* SpaceService::GetInstance() {
  static base::NoDestructor<SpaceService> instance;
  return instance.get();
}

SpaceService::SpaceService() = default;
SpaceService::~SpaceService() = default;

base::Value SpaceService::ErrorResult(const std::string& message,
                                      const std::string& error_code) const {
  base::DictValue dict;
  dict.Set("error", message);
  dict.Set("error_code", error_code);
  return base::Value(std::move(dict));
}

base::Value SpaceService::RejectResult(const std::string& message,
                                       const std::string& error_code) const {
  base::DictValue dict;
  dict.Set("__reject__", true);
  dict.Set("message", message);
  dict.Set("error_code", error_code);
  return base::Value(std::move(dict));
}

base::Value SpaceService::SuccessTask(const Space& space) const {
  base::DictValue dict;
  dict.Set("id", space.id());
  dict.Set("taskId", space.task_id());
  dict.Set("name", space.name());
  return base::Value(std::move(dict));
}

Space* SpaceService::FindSpace(int id) {
  auto it = spaces_.find(id);
  return it == spaces_.end() ? nullptr : it->second.get();
}

const Space* SpaceService::FindSpace(int id) const {
  auto it = spaces_.find(id);
  return it == spaces_.end() ? nullptr : it->second.get();
}

Space* SpaceService::FindSpaceByBrowser(BrowserWindowInterface* browser) {
  if (!browser) {
    return nullptr;
  }
  for (auto& [id, space] : spaces_) {
    if (space && space->browser() == browser) {
      return space.get();
    }
  }
  return nullptr;
}

std::vector<SpaceCardSnapshot> SpaceService::SpaceCardSnapshots() const {
  std::vector<SpaceCardSnapshot> cards;
  cards.reserve(spaces_.size());
  for (const auto& [id, space] : spaces_) {
    if (!space || !space->browser()) {
      continue;
    }
    SpaceCardSnapshot card;
    card.id = id;
    card.name = space->name();
    card.task_status = space->task_status();
    card.ownership = space->ownership();
    cards.push_back(std::move(card));
  }
  return cards;
}

void SpaceService::ShowSpace(int id) {
  Space* space = FindSpace(id);
  if (!space || !space->browser()) {
    return;
  }
  if (ui::BaseWindow* window = space->browser()->GetWindow()) {
    window->Show();
    window->Activate();
  }
}

bool SpaceService::ConfirmSpaceWindowClose(BrowserWindowInterface* browser) {
  Space* space = FindSpaceByBrowser(browser);
  if (!space) {
    return true;
  }
  if (space->close_confirmed()) {
    return true;
  }
  if (close_prompt_open_) {
    return false;
  }
  const int id = space->id();
  int title_id = IDS_BROWSEOKAY_CLOSE_WINDOW_TITLE;
  int message_id = IDS_BROWSEOKAY_CLOSE_WINDOW_TITLE;
  if (space->is_pinned()) {
    title_id = IDS_BROWSEOKAY_CLOSE_PINNED_SPACE;
    message_id = IDS_BROWSEOKAY_CLOSE_PINNED_SPACE;
  } else if (space->ownership() == "agent") {
    title_id = IDS_BROWSEOKAY_CLOSE_SPACE_TITLE;
    message_id = IDS_BROWSEOKAY_CLOSE_SPACE_ACTIVE;
  } else if (space->task_status() == TaskStatus::kRunning ||
             space->task_status() == TaskStatus::kNeedAction) {
    title_id = IDS_BROWSEOKAY_CLOSE_WINDOW_TITLE;
    message_id = IDS_BROWSEOKAY_CLOSE_WINDOW_CANCELS_TASK;
  }
  const std::u16string title = l10n_util::GetStringUTF16(title_id);
  const std::u16string message = l10n_util::GetStringUTF16(message_id);
  close_prompt_open_ = true;
  const bool accepted = AskSpaceConfirm(
      browser, title, message, l10n_util::GetStringUTF16(IDS_BROWSEOKAY_CLOSE),
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_CANCEL));
  close_prompt_open_ = false;
  Space* after = FindSpace(id);
  if (!after || !accepted) {
    return false;
  }
  after->SetCloseConfirmed();
  return true;
}

void SpaceService::OnSpaceBrowserClosed(int id) {
  Space* space = FindSpace(id);
  if (!space) {
    return;
  }
  // User-closed windows leave the registry too. Private download dir
  // deletion stays; explicit allow/allowAndName paths are not this directory.
  DeletePrivateDownloadDirectory(*space);
  spaces_.erase(id);
}

bool SpaceService::IsNameInUse(const std::string& name,
                               std::optional<int> except_id) const {
  for (const auto& [id, space] : spaces_) {
    if (except_id.has_value() && id == *except_id) {
      continue;
    }
    if (space && space->name() == name) {
      return true;
    }
  }
  return false;
}

void SpaceService::PersistSpace(const Space& space) {
  BrowserWindowInterface* browser = space.browser();
  if (!browser) {
    return;
  }
  Profile* profile = browser->GetProfile();
  if (!profile) {
    return;
  }
  SessionService* session = SessionServiceFactory::GetForProfile(profile);
  if (!session) {
    return;
  }
  const SessionID window_id = browser->GetSessionID();
  using space_session::kSpaceCreatedByKey;
  using space_session::kSpaceIdKey;
  using space_session::kSpaceNameKey;
  using space_session::kSpaceOwnershipKey;
  session->AddWindowExtraData(window_id, kSpaceIdKey,
                              base::NumberToString(space.id()));
  session->AddWindowExtraData(window_id, kSpaceNameKey, space.name());
  session->AddWindowExtraData(window_id, kSpaceCreatedByKey, space.created_by());
  session->AddWindowExtraData(window_id, kSpaceOwnershipKey, space.ownership());
  session->AddWindowExtraData(window_id, space_session::kSpaceUserInControlKey,
                              space.user_in_control() ? "1" : "0");
  session->AddWindowExtraData(
      window_id, space_session::kSpaceUserInControlReasonKey,
      space.user_in_control_reason());
  session->AddWindowExtraData(
      window_id, space_session::kSpaceTaskStatusKey,
      base::NumberToString(static_cast<int>(space.task_status())));
}

Space* SpaceService::RegisterSpace(int id,
                                   std::string name,
                                   std::string created_by,
                                   std::string ownership,
                                   std::string profile_basename,
                                   std::string profile_display_name,
                                   BrowserWindowInterface* browser) {
  auto space = std::make_unique<Space>(
      id, std::move(name), std::move(created_by), std::move(ownership),
      std::move(profile_basename), std::move(profile_display_name), browser);
  Space* raw = space.get();
  spaces_[id] = std::move(space);
  if (id >= next_id_) {
    next_id_ = id + 1;
  }
  PersistSpace(*raw);
  if (browser && browser->GetProfile()) {
    AssignPrivateDownloadDirectory(*raw, browser->GetProfile()->GetPath());
  }
  // BrowserView registers the attach hook; no-op until InitViews / hook set.
  RequestAttachSpaceOverlay(browser);
  return raw;
}

void SpaceService::AdoptRestoredBrowser(
    BrowserWindowInterface* browser,
    const std::map<std::string, std::string>& extra_data) {
  if (!browser) {
    return;
  }
  auto id_it = extra_data.find(space_session::kSpaceIdKey);
  if (id_it == extra_data.end()) {
    return;
  }
  int space_id = 0;
  if (!base::StringToInt(id_it->second, &space_id) || space_id <= 0) {
    return;
  }
  if (FindSpace(space_id) || FindSpaceByBrowser(browser)) {
    return;
  }

  std::string name;
  auto name_it = extra_data.find(space_session::kSpaceNameKey);
  if (name_it != extra_data.end()) {
    name = name_it->second;
  }
  if (name.empty()) {
    name = "restored-" + base::NumberToString(space_id);
  }

  std::string created_by = "agent";
  auto created_it = extra_data.find(space_session::kSpaceCreatedByKey);
  if (created_it != extra_data.end() && !created_it->second.empty()) {
    created_by = created_it->second;
  }

  std::string ownership = "user";
  bool delegated = false;
  auto own_it = extra_data.find(space_session::kSpaceOwnershipKey);
  if (own_it != extra_data.end() && !own_it->second.empty()) {
    ownership = own_it->second;
  }
  // Older sessions may have stored the public list value.
  if (ownership == "agentDelegatedToUser") {
    ownership = "agent";
    delegated = true;
  }

  Profile* profile = browser->GetProfile();
  const std::string profile_basename =
      profile ? profile->GetPath().BaseName().AsUTF8Unsafe() : std::string();

  // Avoid RegisterSpace→RequestAttachSpaceOverlay during sync SessionRestore:
  // BrowserView/contents may not be ready; defer overlay attach.
  auto space = std::make_unique<Space>(
      space_id, std::move(name), std::move(created_by), std::move(ownership),
      profile_basename, ProfileDisplayName(profile), browser);
  Space* raw = space.get();
  spaces_[space_id] = std::move(space);
  if (space_id >= next_id_) {
    next_id_ = space_id + 1;
  }
  AssignPrivateDownloadDirectory(*raw, profile ? profile->GetPath()
                                               : base::FilePath());
  auto status_it = extra_data.find(space_session::kSpaceTaskStatusKey);
  int status_value = 0;
  if (status_it != extra_data.end() &&
      base::StringToInt(status_it->second, &status_value) &&
      status_value >= static_cast<int>(TaskStatus::kNone) &&
      status_value <= static_cast<int>(TaskStatus::kFailed)) {
    raw->SetTaskStatus(static_cast<TaskStatus>(status_value));
  }
  auto control_it = extra_data.find(space_session::kSpaceUserInControlKey);
  const bool user_in_control =
      delegated ||
      (control_it != extra_data.end() && control_it->second == "1");
  if (user_in_control && raw->IsAssignedToAgent()) {
    std::string reason = "manual_takeover";
    auto reason_it =
        extra_data.find(space_session::kSpaceUserInControlReasonKey);
    if (reason_it != extra_data.end() && !reason_it->second.empty()) {
      reason = reason_it->second;
    }
    raw->SetUserInControl(true, reason);
  }
  PersistSpace(*raw);
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<SpaceService> self,
                        BrowserWindowInterface* browser) {
                       if (!self || !browser) {
                         return;
                       }
                       RequestAttachSpaceOverlay(browser);
                     },
                     weak_factory_.GetWeakPtr(), browser));
}

void SpaceService::MaybeAttachOverlayViews(BrowserWindowInterface* browser,
                                           views::View* contents_parent) {
  if (!browser || !contents_parent) {
    return;
  }
  Space* space = FindSpaceByBrowser(browser);
  if (!space || space->overlay()) {
    return;
  }
  auto* overlay = contents_parent->AddChildView(
      std::make_unique<SpaceOverlayView>(space->id()));
  // Fill the contents parent so Layout can place the control bar.
  overlay->SetBoundsRect(contents_parent->GetLocalBounds());
  space->SetOverlay(overlay);
}

void SpaceService::HandleOverlayTakeOverPressed(int space_id) {
  Space* space = FindSpace(space_id);
  if (!space || !space->IsAssignedToAgent()) {
    // Done / Failed / plain user windows are resumed with claimTaskSpace,
    // not by the overlay Take over button.
    return;
  }
  if (space->user_in_control()) {
    // "Return to agent" hands the same task back. Ownership stays agent.
    space->SetUserInControl(false);
  } else {
    // "Take over" is the user taking the running task.
    space->SetUserInControl(true, "manual_takeover");
  }
  OnSpaceControlChanged(*space);
}

void SpaceService::HandleOverlayStopPressed(int space_id) {
  Space* space = FindSpace(space_id);
  if (!space) {
    return;
  }
  if (space->task_status() == TaskStatus::kDone ||
      space->task_status() == TaskStatus::kFailed) {
    return;
  }
  space->SetTaskStatus(TaskStatus::kFailed);
  space->SetUserInControl(false);
  space->SetOwnership("user");
  OnSpaceControlChanged(*space);
}

void SpaceService::OnSpaceControlChanged(Space& space) {
  PersistSpace(space);
}

void SpaceService::NotifyDeviceChooserShown(content::WebContents* contents,
                                            const std::string& reason) {
  if (!contents || reason.empty()) {
    return;
  }
  for (auto& [id, space] : spaces_) {
    if (!space || !space->browser()) {
      continue;
    }
    TabStripModel* model = space->browser()->GetTabStripModel();
    if (!model ||
        model->GetIndexOfWebContents(contents) == TabStripModel::kNoTab) {
      continue;
    }
    if (space->user_control_tracker()) {
      space->user_control_tracker()->OnDeviceChooserPrompt(contents, reason);
    }
    return;
  }
}

Profile* SpaceService::ResolveProfile(
    const std::optional<std::string>& profile_id,
    base::Value* error_out) {
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    *error_out =
        ErrorResult("No active browser", ego_errors::kBrowserUnavailable);
    return nullptr;
  }
  ProfileManager* manager = g_browser_process->profile_manager();

  const bool use_default = !profile_id.has_value() || profile_id->empty() ||
                           *profile_id == "default";
  if (use_default) {
    Profile* profile = ProfileManager::GetLastUsedProfile();
    if (!profile) {
      *error_out =
          ErrorResult("No active browser", ego_errors::kBrowserUnavailable);
      return nullptr;
    }
    return profile;
  }

  const base::FilePath user_data = manager->user_data_dir();
  const base::FilePath path = user_data.AppendASCII(*profile_id);
  Profile* profile = manager->GetProfileByPath(path);
  if (!profile) {
    ProfileAttributesStorage& storage = manager->GetProfileAttributesStorage();
    for (ProfileAttributesEntry* entry :
         storage.GetAllProfilesAttributesSortedByNameWithCheck()) {
      if (!entry) {
        continue;
      }
      if (entry->GetPath().BaseName().AsUTF8Unsafe() == *profile_id) {
        profile = manager->GetProfileByPath(entry->GetPath());
        break;
      }
    }
  }
  if (!profile) {
    *error_out =
        ErrorResult("Profile not found", ego_errors::kProfileNotFound);
    return nullptr;
  }
  return profile;
}

Space* SpaceService::RequireSelectedSpace(std::optional<int> selected_space_id,
                                          base::Value* error_out) {
  if (!selected_space_id.has_value()) {
    *error_out = ErrorResult("Task space not selected",
                             ego_errors::kTaskSpaceNotSelected);
    return nullptr;
  }
  Space* space = FindSpace(*selected_space_id);
  if (!space || !space->browser()) {
    *error_out = ErrorResult(EgoTaskSpaceNotFoundMessage(*selected_space_id),
                             ego_errors::kTaskSpaceNotFound);
    return nullptr;
  }
  return space;
}

bool SpaceService::EnsureAgentControl(Space& space, base::Value* error_out) {
  // Delegated spaces are still the agent's task. Ended and user-created
  // spaces are not: takeOver cannot resume them.
  if (space.user_in_control() && space.IsAssignedToAgent()) {
    *error_out = ErrorResult(
        EgoControlErrorMessage(space.user_in_control_reason()),
        ego_errors::kTaskSpaceUserInControl);
    return false;
  }
  if (!space.IsAssignedToAgent()) {
    *error_out = ErrorResult(EgoTaskSpaceInactiveMessage(space.id()),
                             ego_errors::kTaskSpaceInactive);
    return false;
  }
  return true;
}

base::Value SpaceService::ListTaskSpaces() {
  base::ListValue list;
  for (const auto& [id, space] : spaces_) {
    if (!space) {
      continue;
    }
    if (space->ownership() == "agent" && !space->browser()) {
      continue;
    }
    list.Append(space->ToListEntry());
  }
  base::DictValue result;
  result.Set("taskSpaces", std::move(list));
  return base::Value(std::move(result));
}

base::Value SpaceService::CreateTaskSpace(
    const std::string& name,
    const std::optional<std::string>& profile_id) {
  if (name.empty()) {
    return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
  }
  if (IsNameInUse(name, std::nullopt)) {
    return ErrorResult(EgoTaskSpaceNameInUseMessage(name),
                       ego_errors::kTaskSpaceNameInUse);
  }

  base::Value error;
  Profile* profile = ResolveProfile(profile_id, &error);
  if (!profile) {
    return error;
  }

  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/false);
  create_params.should_trigger_session_restore = false;
  // Tracked by SessionService so Space id survives restart (design §5.4).
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = ui::mojom::WindowShowState::kInactive;

  BrowserWindowInterface* browser = CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return ErrorResult("No active browser", ego_errors::kBrowserUnavailable);
  }
  if (ui::BaseWindow* window = browser->GetWindow()) {
    window->ShowInactive();
  }
  // Faithful: ego task spaces start with one blank tab.
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("about:blank"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
    Navigate(&blank);
  }

  const std::string profile_basename =
      profile->GetPath().BaseName().AsUTF8Unsafe();
  const int id = next_id_++;
  Space* raw =
      RegisterSpace(id, name, /*created_by=*/"agent", /*ownership=*/"agent",
                    profile_basename, ProfileDisplayName(profile), browser);
  return SuccessTask(*raw);
}

BrowserWindowInterface* SpaceService::CreateUserSpace(Profile* profile) {
  if (!profile) {
    profile = g_browser_process->profile_manager()->GetLastUsedProfile();
  }
  if (!profile) {
    return nullptr;
  }
  std::string name;
  for (int n = 1; n < 10000; ++n) {
    name = "Space " + base::NumberToString(n);
    if (!IsNameInUse(name, std::nullopt)) {
      break;
    }
  }
  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/true);
  create_params.should_trigger_session_restore = false;
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = ui::mojom::WindowShowState::kNormal;
  BrowserWindowInterface* browser = CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return nullptr;
  }
  if (ui::BaseWindow* window = browser->GetWindow()) {
    window->Show();
    window->Activate();
  }
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("about:blank"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
    Navigate(&blank);
  }
  const std::string profile_basename =
      profile->GetPath().BaseName().AsUTF8Unsafe();
  const int id = next_id_++;
  RegisterSpace(id, name, /*created_by=*/"user", /*ownership=*/"user",
                profile_basename, ProfileDisplayName(profile), browser);
  return browser;
}

void SpaceService::ContainSpaceNavigation(NavigateParams* params) {
  if (!params) {
    return;
  }
  if (params->disposition != WindowOpenDisposition::NEW_WINDOW &&
      params->disposition != WindowOpenDisposition::NEW_POPUP) {
    return;
  }
  BrowserWindowInterface* browser = params->browser.get();
  if (!browser && params->source_contents) {
    browser = GlobalBrowserCollection::GetInstance()->FindBrowserWithTab(
        params->source_contents);
  }
  Space* space = browser ? FindSpaceByBrowser(browser) : nullptr;
  if (!space || !space->browser()) {
    return;
  }
  const bool background = space->ownership() == "agent" &&
                          !space->user_in_control();
  params->browser = space->browser();
  params->disposition = background ? WindowOpenDisposition::NEW_BACKGROUND_TAB
                                   : WindowOpenDisposition::NEW_FOREGROUND_TAB;
  if (background) {
    params->window_action = NavigateParams::WindowAction::kNoAction;
  }
}

base::Value SpaceService::ClaimTaskSpace(
    int id,
    const std::optional<std::string>& name) {
  Space* space = FindSpace(id);
  if (!space || !space->browser()) {
    return ErrorResult(EgoTaskSpaceNotFoundMessage(id),
                       ego_errors::kTaskSpaceNotFound);
  }
  if (name.has_value()) {
    if (name->empty()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    if (IsNameInUse(*name, id)) {
      return ErrorResult(EgoTaskSpaceNameInUseMessage(*name),
                         ego_errors::kTaskSpaceNameInUse);
    }
  }
  // ego claimTaskSpace does not show a browser dialog. The agent asks the
  // user first, then this call transfers ownership immediately.
  if (name.has_value()) {
    space->SetName(*name);
  }
  space->SetTaskStatus(TaskStatus::kRunning);
  space->SetOwnership("agent");
  space->SetUserInControl(false);
  PersistSpace(*space);
  return SuccessTask(*space);
}

base::Value SpaceService::CloseTaskSpace(
    std::optional<int> selected_space_id) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  const int id = space->id();
  const std::string msg = base::NumberToString(id) + " task space closed.";
  if (ui::BaseWindow* window = space->browser()->GetWindow()) {
    window->Close();
  }
  Space* after = FindSpace(id);
  if (after && !after->close_confirmed()) {
    return ErrorResult("Failed to close task space: cancelled",
                       ego_errors::kOperationFailed);
  }
  if (after) {
    DeletePrivateDownloadDirectory(*after);
    spaces_.erase(id);
  }
  return base::Value(msg);
}

base::Value SpaceService::CompleteTaskSpace(
    std::optional<int> selected_space_id) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  space->SetTaskStatus(TaskStatus::kDone);
  space->SetOwnership("user");
  space->SetUserInControl(false);
  space->SetAgentTaskState({});
  PersistSpace(*space);
  return base::Value(base::NumberToString(space->id()) +
                     " task space completed.");
}

base::Value SpaceService::HandOffTaskSpace(
    std::optional<int> selected_space_id) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!space->IsAssignedToAgent()) {
    return ErrorResult(EgoTaskSpaceInactiveMessage(space->id()),
                       ego_errors::kTaskSpaceInactive);
  }
  // A permission prompt already delegated the Space; keep that reason key.
  if (!space->user_in_control()) {
    space->SetUserInControl(true, "manual_takeover");
  }
  PersistSpace(*space);
  return base::Value(base::NumberToString(space->id()) +
                     " has been handed off to the user.");
}

base::Value SpaceService::TakeOverTaskSpace(
    std::optional<int> selected_space_id) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  // Ended and user-created Spaces stay put. The agent must claimTaskSpace.
  if (!space->IsAssignedToAgent()) {
    return ErrorResult(EgoTaskSpaceInactiveMessage(space->id()),
                       ego_errors::kTaskSpaceInactive);
  }
  space->SetUserInControl(false);
  PersistSpace(*space);
  return base::Value(base::NumberToString(space->id()) +
                     " has been taken over by the agent.");
}

base::Value SpaceService::SetAgentTaskState(
    std::optional<int> selected_space_id,
    const std::string& state) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  space->SetAgentTaskState(state);
  return base::Value(base::NumberToString(space->id()) + " state updated.");
}

base::Value SpaceService::CreateTab(std::optional<int> selected_space_id,
                                    const std::string& url) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }

  NavigateParams params(space->browser(), GURL(url), ui::PAGE_TRANSITION_TYPED);
  params.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
  Navigate(&params);

  content::WebContents* contents = params.navigated_or_inserted_contents;
  TabStripModel* model = space->browser()->GetTabStripModel();
  int index = model && contents ? model->GetIndexOfWebContents(contents) : -1;
  bool active = model && index >= 0 && index == model->active_index();
  return base::Value(MakeTabDescriptor(contents, index, active));
}

base::Value SpaceService::ListTabs(std::optional<int> selected_space_id) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  base::DictValue result;
  result.Set("tabs", space->ListTabs());
  return base::Value(std::move(result));
}

void SpaceService::TakeSnapshot(std::optional<int> selected_space_id,
                                SnapshotOptions options,
                                ValueCallback callback) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    const base::DictValue& err = error.GetDict();
    const std::string* msg = err.FindString("error");
    const std::string* code = err.FindString("error_code");
    std::move(callback).Run(
        RejectResult(msg ? *msg : "Task space not selected",
                     code ? *code : ego_errors::kTaskSpaceNotSelected));
    return;
  }
  if (!EnsureAgentControl(*space, &error)) {
    const base::DictValue& err = error.GetDict();
    const std::string* msg = err.FindString("error");
    const std::string* code = err.FindString("error_code");
    std::move(callback).Run(
        RejectResult(msg ? *msg : "Task space is under user control",
                     code ? *code : ego_errors::kTaskSpaceUserInControl));
    return;
  }

  content::WebContents* contents = space->ActiveWebContents();
  if (!contents || !contents->GetPrimaryMainFrame() ||
      !contents->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    std::move(callback).Run(
        RejectResult(contents ? "Failed to get web contents"
                              : "No active web contents",
                     ego_errors::kWebContentsUnavailable));
    return;
  }

  const int space_id = space->id();
  blink::mojom::AIPageContentOptionsPtr apc_options =
      optimization_guide::ActionableAIPageContentOptions(
          /*on_critical_path=*/true);
  optimization_guide::GetAIPageContent(
      contents, std::move(apc_options),
      base::BindOnce(
          [](base::WeakPtr<SpaceService> self, int space_id,
             SnapshotOptions options, ValueCallback callback,
             optimization_guide::AIPageContentResultOrError result) {
            if (!self) {
              std::move(callback).Run(base::Value());
              return;
            }
            Space* space = self->FindSpace(space_id);
            if (!space || !space->browser()) {
              std::move(callback).Run(self->RejectResult(
                  EgoTaskSpaceNotFoundMessage(space_id),
                  ego_errors::kTaskSpaceNotFound));
              return;
            }
            if (space->user_in_control() && space->IsAssignedToAgent()) {
              std::move(callback).Run(self->RejectResult(
                  EgoControlErrorMessage(space->user_in_control_reason()),
                  ego_errors::kTaskSpaceUserInControl));
              return;
            }
            if (!space->IsAssignedToAgent()) {
              std::move(callback).Run(self->RejectResult(
                  EgoTaskSpaceInactiveMessage(space_id),
                  ego_errors::kTaskSpaceInactive));
              return;
            }
            if (!result.has_value()) {
              std::move(callback).Run(self->RejectResult(
                  result.error().empty() ? "Snapshot failed" : result.error(),
                  ego_errors::kSnapshotFailed));
              return;
            }
            std::move(callback).Run(BuildEgoSnapshot(*result, options));
          },
          weak_factory_.GetWeakPtr(), space_id, std::move(options),
          std::move(callback)));
}

base::Value SpaceService::AnimationHighlightMouseToPosition(
    std::optional<int> selected_space_id,
    double x,
    double y) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }

  // Prefer Space chrome overlay (design §5.6); fall back to page JS ring.
  if (SpaceOverlayView* overlay = space->overlay()) {
    overlay->ShowMouseHighlight(x, y);
    return base::Value(base::NumberToString(space->id()) +
                       " mouse highlight shown.");
  }

  content::WebContents* contents = space->ActiveWebContents();
  if (!contents || !contents->GetPrimaryMainFrame() ||
      !contents->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    return ErrorResult("Web contents unavailable",
                       ego_errors::kWebContentsUnavailable);
  }

  const std::u16string script = base::UTF8ToUTF16(base::StringPrintf(
      R"((function(x,y){
  try {
    var id='__browseokay_mouse_hl__';
    var el=document.getElementById(id);
    if(!el){
      el=document.createElement('div');
      el.id=id;
      el.style.cssText='position:fixed;z-index:2147483647;pointer-events:none;'
        +'width:28px;height:28px;margin:-14px 0 0 -14px;border-radius:50%%;'
        +'border:2px solid #ff6a00;box-shadow:0 0 0 3px rgba(255,106,0,.35);'
        +'transition:opacity .25s ease';
      (document.documentElement||document.body).appendChild(el);
    }
    el.style.left=x+'px';
    el.style.top=y+'px';
    el.style.opacity='1';
    clearTimeout(el.__bkTimer);
    el.__bkTimer=setTimeout(function(){el.style.opacity='0';},650);
  } catch(e) {}
})(%.2f,%.2f);)",
      x, y));

  contents->GetPrimaryMainFrame()->ExecuteJavaScriptInIsolatedWorld(
      script, base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);

  return base::Value(base::NumberToString(space->id()) +
                     " mouse highlight shown.");
}

}  // namespace browseokay
