// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/ego_command_dispatcher.h"

#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "components/version_info/version_info.h"

namespace browseokay {

EgoCommandDispatcher::EgoCommandDispatcher() = default;
EgoCommandDispatcher::~EgoCommandDispatcher() = default;

void EgoCommandDispatcher::SetSelectedSpaceId(std::optional<int> space_id) {
  selected_space_id_ = space_id;
}

base::Value EgoCommandDispatcher::ErrorResult(
    const std::string& message,
    const std::string& error_code) const {
  base::Value::Dict dict;
  dict.Set("error", message);
  dict.Set("error_code", error_code);
  return base::Value(std::move(dict));
}

base::Value EgoCommandDispatcher::RejectResult(
    const std::string& message,
    const std::string& error_code) const {
  // Helper maps this sentinel into a rejected Promise for snapshot().
  base::Value::Dict dict;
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
  base::Value::Dict dict;
  dict.Set("currentVersion", std::string(version_info::GetVersionNumber()));
  dict.Set("updateAvailable", false);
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

  base::Value::List profiles;
  for (ProfileAttributesEntry* entry : entries) {
    if (!entry) {
      continue;
    }
    base::Value::Dict profile;
    // ego uses directory basename as id (e.g. "Default", "Profile 1").
    profile.Set("id", entry->GetPath().BaseName().AsUTF8Unsafe());
    profile.Set("name", base::UTF16ToUTF8(entry->GetName()));
    profile.Set("isDefault", entry->GetPath() ==
                                 g_browser_process->profile_manager()
                                     ->GetLastUsedProfileDir());
    profiles.Append(std::move(profile));
  }

  base::Value::Dict result;
  result.Set("profiles", std::move(profiles));
  return base::Value(std::move(result));
}

base::Value EgoCommandDispatcher::Dispatch(const std::string& name,
                                           const base::Value::List& params) {
  if (name == "getBrowserVersion") {
    return GetBrowserVersion();
  }
  if (name == "listProfiles") {
    return ListProfiles();
  }
  if (name == "listTaskSpaces" || name == "createTaskSpace" ||
      name == "claimTaskSpace" || name == "closeTaskSpace" ||
      name == "completeTaskSpace" || name == "handOffTaskSpace" ||
      name == "takeOverTaskSpace" || name == "setAgentTaskState" ||
      name == "createTab" || name == "listTabs" ||
      name == "animationHighlightMouseToPosition") {
    // SpaceService not wired yet — faithful error object, not a new API.
    return NotImplemented(name);
  }
  if (name == "snapshot") {
    return RejectResult("Not implemented: snapshot",
                        ego_errors::kSnapshotFailed);
  }
  return NotImplemented(name);
}

}  // namespace browseokay
