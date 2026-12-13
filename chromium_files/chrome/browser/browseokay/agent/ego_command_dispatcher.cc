// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/ego_command_dispatcher.h"

#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/agent/workspace_commands.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/snapshot/snapshot_builder.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "components/version_info/version_info.h"

namespace browseokay {
namespace {

// Reads params[index] as string when present; nullopt if missing.
std::optional<std::string> OptionalStringParam(const base::ListValue& params,
                                               size_t index) {
  if (index >= params.size() || !params[index].is_string()) {
    return std::nullopt;
  }
  return params[index].GetString();
}

std::optional<int> OptionalIntParam(const base::ListValue& params,
                                    size_t index) {
  if (index >= params.size() || !params[index].is_int()) {
    return std::nullopt;
  }
  return params[index].GetInt();
}

std::optional<double> OptionalDoubleParam(const base::ListValue& params,
                                          size_t index) {
  if (index >= params.size()) {
    return std::nullopt;
  }
  if (params[index].is_double()) {
    return params[index].GetDouble();
  }
  if (params[index].is_int()) {
    return static_cast<double>(params[index].GetInt());
  }
  return std::nullopt;
}

}  // namespace

EgoCommandDispatcher::EgoCommandDispatcher() = default;
EgoCommandDispatcher::~EgoCommandDispatcher() = default;

// static
bool EgoCommandDispatcher::IsAsyncMethod(const std::string& name) {
  return name == "snapshot" || name == "fillTotp" || name == "getTotpCode";
}

void EgoCommandDispatcher::SetSelectedSpaceId(std::optional<int> space_id) {
  selected_space_id_ = space_id;
}

base::Value EgoCommandDispatcher::ErrorResult(
    const std::string& message,
    const std::string& error_code) const {
  base::DictValue dict;
  dict.Set("error", message);
  dict.Set("error_code", error_code);
  return base::Value(std::move(dict));
}

base::Value EgoCommandDispatcher::RejectResult(
    const std::string& message,
    const std::string& error_code) const {
  // Helper maps this sentinel into a rejected Promise for snapshot().
  base::DictValue dict;
  dict.Set("__reject__", true);
  dict.Set("message", message);
  dict.Set("error_code", error_code);
  return base::Value(std::move(dict));
}

base::Value EgoCommandDispatcher::NotImplemented(
    const std::string& name) const {
  return ErrorResult("Not implemented: " + name,
                     ego_errors::kOperationFailed);
}

base::Value EgoCommandDispatcher::GetBrowserVersion() {
  base::DictValue dict;
  dict.Set("currentVersion", std::string(version_info::GetVersionNumber()));
  dict.Set("updateAvailable", LocalUpdateAvailable());
  return base::Value(std::move(dict));
}

base::Value EgoCommandDispatcher::ListProfiles() {
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    return ErrorResult("Browser unavailable", ego_errors::kBrowserUnavailable);
  }

  ProfileAttributesStorage& storage =
      g_browser_process->profile_manager()->GetProfileAttributesStorage();
  std::vector<ProfileAttributesEntry*> entries =
      storage.GetAllProfilesAttributesSortedByNameWithCheck();

  base::ListValue profiles;
  for (ProfileAttributesEntry* entry : entries) {
    if (!entry) {
      continue;
    }
    base::DictValue profile;
    // ego uses directory basename as id (e.g. "Default", "Profile 1").
    profile.Set("id", entry->GetPath().BaseName().AsUTF8Unsafe());
    profile.Set("name", base::UTF16ToUTF8(entry->GetName()));
    profile.Set("isDefault", entry->GetPath() ==
                                 g_browser_process->profile_manager()
                                     ->GetLastUsedProfileDir());
    profiles.Append(std::move(profile));
  }

  base::DictValue result;
  result.Set("profiles", std::move(profiles));
  return base::Value(std::move(result));
}

void EgoCommandDispatcher::DispatchAsync(const std::string& name,
                                         const base::ListValue& params,
                                         DispatchCallback callback) {
  if (name == "snapshot") {
    ParsedSnapshotOptions parsed = ParseSnapshotOptions(params);
    if (!parsed.ok) {
      std::move(callback).Run(
          RejectResult(parsed.error, ego_errors::kInvalidArgument));
      return;
    }
    SpaceService::GetInstance()->TakeSnapshot(
        selected_space_id_, std::move(parsed.options), std::move(callback));
    return;
  }
  if (name == "fillTotp" || name == "getTotpCode") {
    std::optional<std::string> account_hint;
    if (!params.empty()) {
      if (params[0].is_string()) {
        account_hint = params[0].GetString();
      } else if (params[0].is_dict()) {
        if (const std::string* acc = params[0].GetDict().FindString("account")) {
          account_hint = *acc;
        }
      } else {
        std::move(callback).Run(ErrorResult(
            name == "fillTotp"
                ? "ego.fillTotp(options?) expects no args, string, or { account? }."
                : "ego.getTotpCode(options?) expects no args, string, or { account? }.",
            ego_errors::kInvalidArgument));
        return;
      }
    }
    if (name == "fillTotp") {
      SpaceService::GetInstance()->FillTotpForAgent(
          selected_space_id_, std::move(account_hint), std::move(callback));
    } else {
      SpaceService::GetInstance()->GetTotpCodeForAgent(
          selected_space_id_, std::move(account_hint), std::move(callback));
    }
    return;
  }
  // Fallback: sync path.
  std::move(callback).Run(Dispatch(name, params));
}

base::Value EgoCommandDispatcher::Dispatch(const std::string& name,
                                           const base::ListValue& params) {
  SpaceService* spaces = SpaceService::GetInstance();

  if (name == "getBrowserVersion") {
    return GetBrowserVersion();
  }
  if (name == "listProfiles") {
    return ListProfiles();
  }
  if (name == "listTaskSpaces") {
    return spaces->ListTaskSpaces();
  }
  if (name == "createTaskSpace") {
    std::optional<std::string> space_name = OptionalStringParam(params, 0);
    if (!space_name.has_value()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    return spaces->CreateTaskSpace(*space_name,
                                   OptionalStringParam(params, 1));
  }
  if (name == "claimTaskSpace") {
    std::optional<int> id = OptionalIntParam(params, 0);
    if (!id.has_value()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    return spaces->ClaimTaskSpace(*id, OptionalStringParam(params, 1));
  }
  if (name == "closeTaskSpace") {
    return spaces->CloseTaskSpace(selected_space_id_);
  }
  if (name == "completeTaskSpace") {
    return spaces->CompleteTaskSpace(selected_space_id_);
  }
  if (name == "handOffTaskSpace") {
    return spaces->HandOffTaskSpace(selected_space_id_);
  }
  if (name == "takeOverTaskSpace") {
    return spaces->TakeOverTaskSpace(selected_space_id_);
  }
  if (name == "setAgentTaskState") {
    std::optional<std::string> state = OptionalStringParam(params, 0);
    if (!state.has_value()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    return spaces->SetAgentTaskState(selected_space_id_, *state);
  }
  if (name == "createTab") {
    std::optional<std::string> url = OptionalStringParam(params, 0);
    if (!url.has_value()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    return spaces->CreateTab(selected_space_id_, *url);
  }
  if (name == "listTabs") {
    return spaces->ListTabs(selected_space_id_);
  }
  if (name == "animationHighlightMouseToPosition") {
    std::optional<double> x = OptionalDoubleParam(params, 0);
    std::optional<double> y = OptionalDoubleParam(params, 1);
    if (!x.has_value() || !y.has_value()) {
      return ErrorResult("Invalid argument", ego_errors::kInvalidArgument);
    }
    return spaces->AnimationHighlightMouseToPosition(
        selected_space_id_, *x, *y, OptionalStringParam(params, 2));
  }
  if (name == "markTaskSpaceError") {
    if (params.empty() || !params[0].is_string()) {
      return ErrorResult(
          "ego.markTaskSpaceError(message) expects a string error message.",
          ego_errors::kInvalidArgument);
    }
    return spaces->MarkTaskSpaceError(selected_space_id_,
                                      params[0].GetString());
  }
  if (name == "deleteSpaces") {
    if (params.empty() || !params[0].is_dict()) {
      return ErrorResult(
          "ego.deleteSpaces(options) expects either {scope: 'all'|'task'} or "
          "{ids: number[]} options.",
          ego_errors::kInvalidArgument);
    }
    return spaces->DeleteSpaces(params[0].GetDict());
  }
  if (name == "showAgentGesture") {
    if (params.empty() || !params[0].is_dict()) {
      return ErrorResult(
          "ego.showAgentGesture(command) expects { type: 'point', x, y }, "
          "{ type: 'press', x?, y? }, { type: 'scroll', deltaX?, deltaY?, x?, "
          "y? }, { type: 'write', chars? }, { type: 'key' }, { type: 'think', "
          "label } or { type: 'outcome', ok }, with finite numbers and x and "
          "y given together.",
          ego_errors::kInvalidArgument);
    }
    return spaces->ShowAgentGesture(selected_space_id_, params[0].GetDict());
  }
  if (name == "snapshot") {
    // Sync callers should use DispatchAsync; keep reject for safety.
    return RejectResult("snapshot requires async dispatch",
                        ego_errors::kSnapshotFailed);
  }
  if (name == "beginAgentControl") {
    base::DictValue opts;
    if (!params.empty() && params[0].is_dict()) {
      opts = params[0].GetDict().Clone();
    }
    return spaces->BeginAgentControl(selected_space_id_, opts);
  }
  if (name == "endAgentControl") {
    base::DictValue opts;
    if (!params.empty() && params[0].is_dict()) {
      opts = params[0].GetDict().Clone();
    }
    return spaces->EndAgentControl(selected_space_id_, opts);
  }
  if (name == "beginUserRecording") {
    base::DictValue opts;
    if (!params.empty() && params[0].is_dict()) {
      opts = params[0].GetDict().Clone();
    }
    return spaces->BeginUserRecording(selected_space_id_, opts);
  }
  if (name == "endUserRecording") {
    base::DictValue opts;
    if (!params.empty() && params[0].is_dict()) {
      opts = params[0].GetDict().Clone();
    }
    return spaces->EndUserRecording(selected_space_id_, opts);
  }
  if (name == "getActiveBrowserContext") {
    base::DictValue opts;
    if (!params.empty() && params[0].is_dict()) {
      opts = params[0].GetDict().Clone();
    }
    return spaces->GetActiveBrowserContext(selected_space_id_, opts);
  }
  auto acquire_workspace_control = [&](const std::string& title,
                                       const std::string& status,
                                       base::Value* error_out) {
    std::optional<std::string> profile_id;
    if (params.size() > 1 && params[1].is_dict()) {
      if (const std::string* p = params[1].GetDict().FindString("profileId");
          p && !p->empty()) {
        profile_id = *p;
      }
    }
    return spaces->AcquireWorkspaceAgentControl(selected_space_id_, profile_id,
                                                title, status, error_out);
  };
  if (name == "ntpGetState") {
    return workspace::NtpGetState(params);
  }
  if (name == "ntpSaveState") {
    base::Value error;
    if (!acquire_workspace_control("新标签页操作", "正在更新新标签页", &error)) {
      return error;
    }
    return workspace::NtpSaveState(params);
  }
  if (name == "bookmarksList") {
    return workspace::BookmarksList(params);
  }
  if (name == "bookmarksAdd") {
    base::Value error;
    if (!acquire_workspace_control("书签整理", "正在添加书签", &error)) {
      return error;
    }
    return workspace::BookmarksAdd(params);
  }
  if (name == "bookmarksUpdate") {
    base::Value error;
    if (!acquire_workspace_control("书签整理", "正在更新书签", &error)) {
      return error;
    }
    return workspace::BookmarksUpdate(params);
  }
  if (name == "bookmarksMove") {
    base::Value error;
    if (!acquire_workspace_control("书签整理", "正在移动书签", &error)) {
      return error;
    }
    return workspace::BookmarksMove(params);
  }
  if (name == "bookmarksRemove") {
    base::Value error;
    if (!acquire_workspace_control("书签整理", "正在移除书签", &error)) {
      return error;
    }
    return workspace::BookmarksRemove(params);
  }
  if (name == "prefsList") {
    return workspace::PrefsList(params);
  }
  if (name == "prefsGet") {
    return workspace::PrefsGet(params);
  }
  if (name == "prefsSet") {
    base::Value error;
    if (!acquire_workspace_control("浏览器设置", "正在更新浏览器设置", &error)) {
      return error;
    }
    return workspace::PrefsSet(params);
  }
  return NotImplemented(name);
}

}  // namespace browseokay
