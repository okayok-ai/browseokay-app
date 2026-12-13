// Copyright 2026 Okayok AI
// Phase 1: one Space = one Browser window (design §5.4). Faithful ego fields.

#ifndef CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_H_
#define CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_H_

#include <memory>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "ui/gfx/geometry/size.h"

class BrowserWindowInterface;
class SkBitmap;

namespace content {
class WebContents;
}

namespace browseokay {

class SpaceDevToolsClient;
class SpaceOverlayView;
class SpaceTargetDiscovery;
class UserControlTracker;

// Window task phases. 1–4 match ego's task-list status ids
// (Running, Need your action, Done, Failed). kNone is a plain user window.
enum class TaskStatus {
  kNone = 0,
  kRunning = 1,
  kNeedAction = 2,
  kDone = 3,
  kFailed = 4,
};

// Where a Space writes downloads. Default is the Space-private directory.
enum class SpaceDownloadBehavior {
  kDefault,
  kAllow,
  kAllowAndName,
  kDeny,
};

struct ParkedTabGroup {
  ParkedTabGroup();
  ~ParkedTabGroup();
  ParkedTabGroup(const ParkedTabGroup&);
  ParkedTabGroup(ParkedTabGroup&&);
  ParkedTabGroup& operator=(ParkedTabGroup&&);

  tab_groups::TabGroupVisualData visual_data;
};

struct ParkedTab {
  ParkedTab();
  ~ParkedTab();
  ParkedTab(ParkedTab&&);
  ParkedTab& operator=(ParkedTab&&);

  std::unique_ptr<content::WebContents> contents;
  bool pinned = false;
  int group_index = -1;
};

// Stored ownership is "agent" | "user". created_by is sticky.
// listTaskSpaces reports "agentDelegatedToUser" while an agent-owned Space
// is handed to the user (handoff or a permission prompt). That value is not
// stored; it is derived from ownership + user_in_control.
//
// A Space is a window + registry entry, not a storage partition: every Space
// of the same profile shares cookies and localStorage. Verified against ego
// lite 0.6.2.5 behaviour (cookie/localStorage written in one task space are
// visible in another), so one BrowserContext per profile matches ego.
class Space {
 public:
  Space(int id,
        std::string name,
        std::string created_by,
        std::string ownership,
        std::string profile_id,
        std::string profile_name,
        BrowserWindowInterface* browser);
  ~Space();

  Space(const Space&) = delete;
  Space& operator=(const Space&) = delete;

  int id() const { return id_; }
  const std::string& name() const { return name_; }
  const std::string& task_id() const { return name_; }
  const std::string& created_by() const { return created_by_; }
  const std::string& ownership() const { return ownership_; }
  const std::string& profile_id() const { return profile_id_; }
  const std::string& profile_name() const { return profile_name_; }
  bool user_in_control() const { return user_in_control_; }
  const std::string& user_in_control_reason() const {
    return user_in_control_reason_;
  }
  const std::string& agent_task_state() const { return agent_task_state_; }
  const std::string& temporary_agent_title() const {
    return temporary_agent_title_;
  }
  bool user_recording() const { return user_recording_; }
  TaskStatus task_status() const { return task_status_; }
  BrowserWindowInterface* browser() const { return browser_; }

  // AgentConnection holds a WeakPtr: closing the window or deleteSpaces can
  // erase the Space while a helper is still connected (kernel fix K1).
  base::WeakPtr<Space> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

  // Set once the user accepts the close dialog, so the second close pass
  // (tabs draining) does not ask again.
  bool close_confirmed() const { return close_confirmed_; }
  void SetCloseConfirmed() { close_confirmed_ = true; }
  void ResetCloseConfirmed() { close_confirmed_ = false; }

  // Agent close/delete removes the registry entry. Closing the window does not.
  bool pending_removal() const { return pending_removal_; }
  void SetPendingRemoval() { pending_removal_ = true; }

  // Reattach after the window was closed and the Space stayed registered.
  void AttachBrowser(BrowserWindowInterface* browser);
  // Detach the shared stage Browser when swapping another Space onto the stage
  // without closing the window.
  void DetachStageBrowser();

  bool has_live_tabs() const {
    return browser_ != nullptr || !parked_tabs_.empty();
  }
  bool has_parked_tabs() const { return !parked_tabs_.empty(); }
  const std::vector<ParkedTab>& parked_tabs() const { return parked_tabs_; }
  const std::vector<ParkedTabGroup>& parked_groups() const {
    return parked_groups_;
  }
  int parked_active_index() const { return parked_active_index_; }
  void SetParkedTabs(std::vector<ParkedTab> tabs,
                     int active_index,
                     std::vector<ParkedTabGroup> groups);
  std::vector<ParkedTab> TakeParkedTabs(int* active_index_out,
                                        std::vector<ParkedTabGroup>* groups_out);
  void ClearParkedTabs();

  void SetDiscoverTargets(bool discover);

  void SetTaskError(std::string message);
  const std::string& task_error() const { return task_error_; }

  // Real pin bit. Closing a pinned space asks "Close this pinned space?".
  // Batch close skips pinned spaces.
  bool is_pinned() const { return pinned_; }
  void SetPinned(bool pinned);

  // Explicit side-by-side / detached OS window within its Profile.
  // Detached windows stay visible when switching stage Spaces and open/close
  // independently from the main single-window stage.
  bool is_detached() const { return detached_; }
  void SetDetached(bool detached);

  SpaceDevToolsClient& devtools_client();
  const SpaceDevToolsClient& devtools_client() const;

  UserControlTracker* user_control_tracker() {
    return user_control_tracker_.get();
  }
  SpaceOverlayView* overlay() const { return overlay_; }
  void SetOverlay(SpaceOverlayView* overlay);

  void SetName(std::string name);
  void SetProfile(std::string profile_id, std::string profile_name);
  void SetOwnership(std::string ownership);
  void SetUserInControl(bool in_control, std::string reason = {});
  void SetAgentTaskState(std::string state);
  void SetTemporaryAgentTitle(std::string title);
  void SetUserRecording(bool recording);
  void SetTaskStatus(TaskStatus status);

  // Cached full-window PNG data URL so hidden Spaces in single-window mode
  // keep crisp previews in the Spaces grid.
  const std::string& cached_thumbnail() const { return cached_thumbnail_; }
  void SetCachedThumbnail(std::string data_url);

  // Download policy is per Space so one invocation cannot retarget another.
  void SetDownloadBehavior(SpaceDownloadBehavior behavior, std::string path);
  SpaceDownloadBehavior download_behavior() const { return download_behavior_; }
  const std::string& explicit_download_path() const {
    return explicit_download_path_;
  }
  void SetPrivateDownloadDirectory(base::FilePath directory);
  const base::FilePath& private_download_directory() const {
    return private_download_directory_;
  }

  // True while the agent still owns the task (not finished, not user-created).
  bool IsAssignedToAgent() const;

  // Keeps the active WebContents compositor/renderer awake when the Space
  // window is natively hidden in the background during an agent task.
  void UpdateAgentKeepAlive();

  // listTaskSpaces ownership: agent | agentDelegatedToUser | user.
  std::string ListedOwnership() const;

  // Serializes one listTaskSpaces entry.
  base::DictValue ToListEntry() const;

  // Tab helpers (Space window must still be alive).
  std::vector<std::string> RecentTabTitles(size_t max_titles) const;
  base::ListValue ListTabs() const;
  content::WebContents* ActiveWebContents() const;

  // Asynchronously copies the active tab's surface into a |size| thumbnail.
  // The callback runs on the UI thread exactly once and receives an empty
  // SkBitmap when the window/tab/renderer is gone, the Space is destroyed, or
  // the compositor cannot provide a surface (e.g. a fully hidden window).
  // Never DCHECKs on those paths: the overview draws a placeholder instead.
  void CaptureThumbnail(gfx::Size size,
                        base::OnceCallback<void(const SkBitmap&)> callback);

 private:
  void OnBrowserDidClose(BrowserWindowInterface* browser);
  void NotifyOverlay();

  int id_;
  std::string name_;
  std::string created_by_;
  std::string ownership_;
  std::string profile_id_;
  std::string profile_name_;
  bool close_confirmed_ = false;
  bool pinned_ = false;
  bool detached_ = false;
  bool pending_removal_ = false;
  std::string task_error_;
  bool user_in_control_ = false;
  std::string user_in_control_reason_;
  std::string agent_task_state_;
  std::string temporary_agent_title_;
  bool user_recording_ = false;
  std::string cached_thumbnail_;
  TaskStatus task_status_ = TaskStatus::kNone;
  SpaceDownloadBehavior download_behavior_ = SpaceDownloadBehavior::kDefault;
  std::string explicit_download_path_;
  base::FilePath private_download_directory_;
  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  base::CallbackListSubscription browser_closed_subscription_;
  // Owned by Space so AttachClient survives AgentConnection disconnect (§5.3).
  std::unique_ptr<SpaceDevToolsClient> devtools_client_;
  std::unique_ptr<UserControlTracker> user_control_tracker_;
  std::unique_ptr<SpaceTargetDiscovery> target_discovery_;
  // View is parented under BrowserView contents; not owned here.
  raw_ptr<SpaceOverlayView> overlay_ = nullptr;
  base::WeakPtr<content::WebContents> keepalive_contents_;
  base::ScopedClosureRunner agent_keepalive_capture_;
  std::vector<ParkedTab> parked_tabs_;
  std::vector<ParkedTabGroup> parked_groups_;
  int parked_active_index_ = 0;

  // Must be last: invalidates every AgentConnection's WeakPtr before the
  // members above are torn down.
  base::WeakPtrFactory<Space> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_H_
