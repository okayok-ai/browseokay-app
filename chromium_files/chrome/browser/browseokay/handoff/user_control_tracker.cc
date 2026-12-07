// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/handoff/user_control_tracker.h"

#include "build/build_config.h"
#include "base/scoped_observation.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/permissions/permission_request.h"
#include "components/permissions/permission_request_manager.h"
#include "components/permissions/request_type.h"
#include "content/public/browser/web_contents.h"

namespace browseokay {

std::string EgoControlErrorMessage(const std::string& reason) {
  // Keys the ego SDK maps in nativeErrorText.
  static constexpr const char* kKeys[] = {
      "notifications", "location",           "camera",
      "microphone",    "pan_tilt_zoom_microphone", "midi",
      "bluetooth",     "usb",                "serial",
      "hid",           "protocol_handler",   "manual_takeover",
      "local_network_access", "permission_prompt",
  };
  for (const char* key : kKeys) {
    if (reason == key) {
      return reason;
    }
  }
  return "Task space is under user control";
}

namespace {

// Map Chrome RequestType → ego USER_CONTROL_REASON keys (ego-errors.ts).
std::string EgoReasonForRequestType(permissions::RequestType type) {
  switch (type) {
    case permissions::RequestType::kNotifications:
      return "notifications";
    case permissions::RequestType::kGeolocation:
      return "location";
    case permissions::RequestType::kCameraStream:
      return "camera";
    case permissions::RequestType::kMicStream:
      return "microphone";
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
    case permissions::RequestType::kCameraPanTiltZoom:
      return "pan_tilt_zoom_microphone";
    case permissions::RequestType::kRegisterProtocolHandler:
      return "protocol_handler";
#endif
    case permissions::RequestType::kMidiSysex:
      return "midi";
    case permissions::RequestType::kLocalNetwork:
    case permissions::RequestType::kLoopbackNetwork:
      return "local_network_access";
    default:
      // Unknown browser prompts are still user control, not a manual takeover.
      return "permission_prompt";
  }
}

}  // namespace

class UserControlTracker::TabPermissionObserver
    : public permissions::PermissionRequestManager::Observer {
 public:
  TabPermissionObserver(UserControlTracker* owner,
                        content::WebContents* contents,
                        permissions::PermissionRequestManager* manager)
      : owner_(owner), contents_(contents) {
    observation_.Observe(manager);
  }
  ~TabPermissionObserver() override = default;

  void OnPromptAdded() override { owner_->HandlePromptFromManager(contents_); }
  void OnPromptCreationFailedHiddenTab() override {
    owner_->HandlePromptFromManager(contents_);
  }
  void OnPromptRecreateViewFailed() override {
    owner_->HandlePromptFromManager(contents_);
  }
  void OnPermissionRequestManagerDestructed() override {
    observation_.Reset();
    owner_->HandleManagerDestructed(contents_);
  }

 private:
  raw_ptr<UserControlTracker> owner_;
  raw_ptr<content::WebContents> contents_;
  base::ScopedObservation<permissions::PermissionRequestManager,
                          permissions::PermissionRequestManager::Observer>
      observation_{this};
};

UserControlTracker::UserControlTracker(Space* space) : space_(space) {
  if (!space_ || !space_->browser()) {
    return;
  }
  tab_strip_ = space_->browser()->GetTabStripModel();
  if (!tab_strip_) {
    return;
  }
  tab_strip_->AddObserver(this);
  ObserveExistingTabs();
}

UserControlTracker::~UserControlTracker() {
  permission_observers_.clear();
  if (tab_strip_) {
    tab_strip_->RemoveObserver(this);
    tab_strip_ = nullptr;
  }
}

void UserControlTracker::OnDeviceChooserPrompt(
    content::WebContents* contents,
    const std::string& reason) {
  if (!space_ || !contents || reason.empty()) {
    return;
  }
  TabStripModel* model =
      space_->browser() ? space_->browser()->GetTabStripModel() : nullptr;
  if (!model || model->GetIndexOfWebContents(contents) == TabStripModel::kNoTab) {
    return;
  }
  HandOffForReason(reason);
}

void UserControlTracker::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (change.type() == TabStripModelChange::kInserted) {
    for (const auto& contents : change.GetInsert()->contents) {
      TrackWebContents(contents.contents);
    }
  } else if (change.type() == TabStripModelChange::kRemoved) {
    for (const auto& contents : change.GetRemove()->contents) {
      UntrackWebContents(contents.contents);
    }
  } else if (change.type() == TabStripModelChange::kReplaced) {
    const auto* replace = change.GetReplace();
    UntrackWebContents(replace->old_contents);
    TrackWebContents(replace->new_contents);
  }
}

void UserControlTracker::HandlePromptFromManager(
    content::WebContents* contents) {
  if (!space_ || !contents) {
    return;
  }
  auto* manager =
      permissions::PermissionRequestManager::FromWebContents(contents);
  if (!manager || !manager->IsRequestInProgress()) {
    return;
  }
  HandOffForReason(ReasonForActivePrompt(manager));
}

void UserControlTracker::HandleManagerDestructed(
    content::WebContents* contents) {
  UntrackWebContents(contents);
}

void UserControlTracker::ObserveExistingTabs() {
  if (!tab_strip_) {
    return;
  }
  for (int i = 0; i < tab_strip_->count(); ++i) {
    TrackWebContents(tab_strip_->GetWebContentsAt(i));
  }
}

void UserControlTracker::TrackWebContents(content::WebContents* contents) {
  if (!contents || permission_observers_.contains(contents)) {
    return;
  }
  permissions::PermissionRequestManager::CreateForWebContents(contents);
  auto* manager =
      permissions::PermissionRequestManager::FromWebContents(contents);
  if (!manager) {
    return;
  }
  permission_observers_.emplace(
      contents,
      std::make_unique<TabPermissionObserver>(this, contents, manager));
}

void UserControlTracker::UntrackWebContents(content::WebContents* contents) {
  if (!contents) {
    return;
  }
  permission_observers_.erase(contents);
}

void UserControlTracker::HandOffForReason(const std::string& reason) {
  if (!space_ || space_->user_in_control()) {
    return;
  }
  if (space_->ownership() != "agent") {
    return;
  }
  space_->SetUserInControl(true, reason);
  SpaceService::GetInstance()->OnSpaceControlChanged(*space_);
}

std::string UserControlTracker::ReasonForActivePrompt(
    permissions::PermissionRequestManager* manager) const {
  if (!manager) {
    return "manual_takeover";
  }
  const auto& requests = manager->Requests();
  if (requests.empty() || !requests.front()) {
    return "manual_takeover";
  }
  return EgoReasonForRequestType(requests.front()->request_type());
}

}  // namespace browseokay
