// Copyright 2026 Okayok AI
// Permission / device-chooser prompts → user_in_control (design §5.6).

#ifndef CHROME_BROWSER_BROWSEOKAY_HANDOFF_USER_CONTROL_TRACKER_H_
#define CHROME_BROWSER_BROWSEOKAY_HANDOFF_USER_CONTROL_TRACKER_H_

#include <map>
#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"

class TabStripModel;

namespace content {
class WebContents;
}

namespace permissions {
class PermissionRequestManager;
}

namespace browseokay {

class Space;

// ego `error` text when a Space is under user control. Known reason keys
// (microphone, location, …) are returned as-is so the SDK can map them.
// Page JavaScript dialogs are not a reason: they stay with the Space.
std::string EgoControlErrorMessage(const std::string& reason);

// Observes every tab in a Space window. When a permission bubble appears,
// maps the request type to an ego reason key and hands control to the user.
class UserControlTracker : public TabStripModelObserver {
 public:
  explicit UserControlTracker(Space* space);
  ~UserControlTracker() override;

  UserControlTracker(const UserControlTracker&) = delete;
  UserControlTracker& operator=(const UserControlTracker&) = delete;

  // Device chooser bubbles (bluetooth/usb/serial/hid) from chrome UI hook.
  void OnDeviceChooserPrompt(content::WebContents* contents,
                             const std::string& reason);

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;

 private:
  class TabPermissionObserver;

  void ObserveExistingTabs();
  void TrackWebContents(content::WebContents* contents);
  void UntrackWebContents(content::WebContents* contents);
  void HandlePromptFromManager(content::WebContents* contents);
  void HandleManagerDestructed(content::WebContents* contents);
  void HandOffForReason(const std::string& reason);
  std::string ReasonForActivePrompt(
      permissions::PermissionRequestManager* manager) const;

  raw_ptr<Space> space_ = nullptr;
  raw_ptr<TabStripModel> tab_strip_ = nullptr;
  std::map<content::WebContents*, std::unique_ptr<TabPermissionObserver>>
      permission_observers_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_HANDOFF_USER_CONTROL_TRACKER_H_
