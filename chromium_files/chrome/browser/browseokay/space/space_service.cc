// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/space/space_service.h"

#include <utility>

#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/mojom/window_show_state.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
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

void SpaceService::OnSpaceBrowserClosed(int id) {
  // Keep the Space entry if ownership is user (completed); drop agent spaces
  // whose window was closed externally so listTaskSpaces stays accurate.
  Space* space = FindSpace(id);
  if (!space) {
    return;
  }
  if (space->ownership() == "agent") {
    spaces_.erase(id);
  }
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

  // listProfiles exposes directory basename as id (e.g. "Default").
  const base::FilePath user_data = manager->user_data_dir();
  const base::FilePath path = user_data.AppendASCII(*profile_id);
  Profile* profile = manager->GetProfileByPath(path);
  if (!profile) {
    // Try loading by matching attributes entry path basename.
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
    *error_out = ErrorResult(
        "Task space not found: " + base::NumberToString(*selected_space_id),
        ego_errors::kTaskSpaceNotFound);
    return nullptr;
  }
  return space;
}

bool SpaceService::EnsureAgentControl(Space& space, base::Value* error_out) {
  if (space.user_in_control()) {
    *error_out = ErrorResult("Task space is under user control",
                             ego_errors::kTaskSpaceUserInControl);
    return false;
  }
  if (space.ownership() != "agent") {
    *error_out = ErrorResult("Task space is under user control",
                             ego_errors::kTaskSpaceUserInControl);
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
    // Skip agent spaces whose window already died (defensive).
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
    return ErrorResult("Task space name already in use",
                       ego_errors::kTaskSpaceNameInUse);
  }

  base::Value error;
  Profile* profile = ResolveProfile(profile_id, &error);
  if (!profile) {
    return error;
  }

  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/false);
  create_params.should_trigger_session_restore = false;
  // Phase 1: in-memory ids only. SessionService persistence = M2 (documented).
  create_params.omit_from_session_restore = true;
  create_params.initial_show_state = ui::mojom::WindowShowState::kInactive;

  BrowserWindowInterface* browser = CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return ErrorResult("No active browser", ego_errors::kBrowserUnavailable);
  }
  if (ui::BaseWindow* window = browser->GetWindow()) {
    window->ShowInactive();
  }

  const std::string profile_basename =
      profile->GetPath().BaseName().AsUTF8Unsafe();
  std::string profile_display_name;
  if (g_browser_process && g_browser_process->profile_manager()) {
    ProfileAttributesEntry* entry =
        g_browser_process->profile_manager()
            ->GetProfileAttributesStorage()
            .GetProfileAttributesWithPath(profile->GetPath());
    if (entry) {
      profile_display_name = base::UTF16ToUTF8(entry->GetName());
    }
  }

  const int id = next_id_++;
  auto space = std::make_unique<Space>(id, name, /*created_by=*/"agent",
                                       /*ownership=*/"agent", profile_basename,
                                       profile_display_name, browser);
  Space* raw = space.get();
  spaces_[id] = std::move(space);
  return SuccessTask(*raw);
}

base::Value SpaceService::ClaimTaskSpace(
    int id,
    const std::optional<std::string>& name) {
  Space* space = FindSpace(id);
  if (!space || !space->browser()) {
    return ErrorResult("Task space not found: " + base::NumberToString(id),
                       ego_errors::kTaskSpaceNotFound);
  }
  if (name.has_value()) {
    if (name->empty()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    if (IsNameInUse(*name, id)) {
      return ErrorResult("Task space name already in use",
                         ego_errors::kTaskSpaceNameInUse);
    }
    space->SetName(*name);
  }
  space->SetOwnership("agent");
  space->SetUserInControl(false);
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
  spaces_.erase(id);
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
  space->SetOwnership("user");
  space->SetUserInControl(false);
  space->SetAgentTaskState({});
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
  space->SetUserInControl(true, "hand_off");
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
  space->SetOwnership("agent");
  space->SetUserInControl(false);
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

}  // namespace browseokay
