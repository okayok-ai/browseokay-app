// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/space/space.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/bind_post_task.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/cdp/space_devtools_client.h"
#include "chrome/browser/browseokay/cdp/space_target_discovery.h"
#include "chrome/browser/browseokay/handoff/user_control_tracker.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/space_overlay_view.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkBitmap.h"

namespace browseokay {

ParkedTabGroup::ParkedTabGroup() = default;
ParkedTabGroup::~ParkedTabGroup() = default;
ParkedTabGroup::ParkedTabGroup(const ParkedTabGroup&) = default;
ParkedTabGroup::ParkedTabGroup(ParkedTabGroup&&) = default;
ParkedTabGroup& ParkedTabGroup::operator=(ParkedTabGroup&&) = default;

ParkedTab::ParkedTab() = default;
ParkedTab::~ParkedTab() = default;
ParkedTab::ParkedTab(ParkedTab&&) = default;
ParkedTab& ParkedTab::operator=(ParkedTab&&) = default;

Space::Space(int id,
             std::string name,
             std::string created_by,
             std::string ownership,
             std::string profile_id,
             std::string profile_name,
             BrowserWindowInterface* browser)
    : id_(id),
      name_(std::move(name)),
      created_by_(std::move(created_by)),
      ownership_(std::move(ownership)),
      profile_id_(std::move(profile_id)),
      profile_name_(std::move(profile_name)),
      browser_(nullptr),
      devtools_client_(std::make_unique<SpaceDevToolsClient>()) {
  // Agent-created spaces start Running. A user New Space stays kNone.
  if (ownership_ == "agent") {
    task_status_ = TaskStatus::kRunning;
  }
  target_discovery_ = std::make_unique<SpaceTargetDiscovery>(this);
  AttachBrowser(browser);
}

Space::~Space() {
  agent_keepalive_capture_.RunAndReset();
  keepalive_contents_.reset();
  if (target_discovery_) {
    target_discovery_->Detach();
    target_discovery_.reset();
  }
  if (browser_) {
    UnwatchBrowserActions(browser_);
  }
  if (devtools_client_) {
    devtools_client_->ForceDetachAll();
  }
  overlay_ = nullptr;
  close_confirmed_ = false;
  user_control_tracker_.reset();
  ClearParkedTabs();
}

SpaceDevToolsClient& Space::devtools_client() {
  return *devtools_client_;
}

const SpaceDevToolsClient& Space::devtools_client() const {
  return *devtools_client_;
}

void Space::SetOverlay(SpaceOverlayView* overlay) {
  overlay_ = overlay;
  NotifyOverlay();
}

void Space::SetPinned(bool pinned) {
  pinned_ = pinned;
}

void Space::SetDetached(bool detached) {
  detached_ = detached;
}

void Space::SetTaskError(std::string message) {
  task_error_ = std::move(message);
}

void Space::SetDiscoverTargets(bool discover) {
  if (target_discovery_) {
    target_discovery_->SetEnabled(discover);
  }
}

void Space::AttachBrowser(BrowserWindowInterface* browser) {
  if (browser_) {
    UnwatchBrowserActions(browser_);
  }
  if (target_discovery_) {
    target_discovery_->Detach();
  }
  browser_closed_subscription_ = {};
  overlay_ = nullptr;
  close_confirmed_ = false;
  browser_ = browser;
  if (!browser_) {
    detached_ = false;
  }
  if (browser_) {
    browser_closed_subscription_ = browser_->RegisterBrowserDidClose(
        base::BindRepeating(&Space::OnBrowserDidClose, base::Unretained(this)));
    WatchBrowserActions(browser_);
  }
  user_control_tracker_ = std::make_unique<UserControlTracker>(this);
  if (target_discovery_) {
    target_discovery_->Rebind();
  }
  UpdateAgentKeepAlive();
}

void Space::DetachStageBrowser() {
  if (!browser_) {
    return;
  }
  agent_keepalive_capture_.RunAndReset();
  keepalive_contents_.reset();
  if (target_discovery_) {
    target_discovery_->Detach();
  }
  UnwatchBrowserActions(browser_);
  browser_closed_subscription_ = {};
  overlay_ = nullptr;
  close_confirmed_ = false;
  user_control_tracker_.reset();
  browser_ = nullptr;
  UpdateAgentKeepAlive();
}

void Space::SetParkedTabs(std::vector<ParkedTab> tabs,
                          int active_index,
                          std::vector<ParkedTabGroup> groups) {
  ClearParkedTabs();
  parked_tabs_ = std::move(tabs);
  parked_groups_ = std::move(groups);
  if (parked_tabs_.empty()) {
    parked_active_index_ = 0;
  } else {
    parked_active_index_ = std::clamp(
        active_index, 0, static_cast<int>(parked_tabs_.size()) - 1);
  }
}

std::vector<ParkedTab> Space::TakeParkedTabs(
    int* active_index_out,
    std::vector<ParkedTabGroup>* groups_out) {
  if (active_index_out) {
    *active_index_out = parked_active_index_;
  }
  if (groups_out) {
    *groups_out = std::move(parked_groups_);
  } else {
    parked_groups_.clear();
  }
  parked_groups_.clear();
  parked_active_index_ = 0;
  return std::move(parked_tabs_);
}

void Space::ClearParkedTabs() {
  agent_keepalive_capture_.RunAndReset();
  keepalive_contents_.reset();
  parked_tabs_.clear();
  parked_groups_.clear();
  parked_active_index_ = 0;
}

bool Space::IsAssignedToAgent() const {
  return ownership_ == "agent" && task_status_ != TaskStatus::kDone &&
         task_status_ != TaskStatus::kFailed;
}

std::string Space::ListedOwnership() const {
  // Handoff keeps the Space agent-owned so taskSpace(name) resumes it.
  if (ownership_ == "agent" && user_in_control_) {
    return "agentDelegatedToUser";
  }
  return ownership_;
}

void Space::SetName(std::string name) {
  name_ = std::move(name);
  NotifyOverlay();
}

void Space::SetProfile(std::string profile_id, std::string profile_name) {
  profile_id_ = std::move(profile_id);
  profile_name_ = std::move(profile_name);
  NotifyOverlay();
}

void Space::SetCachedThumbnail(std::string data_url) {
  cached_thumbnail_ = std::move(data_url);
}

void Space::SetOwnership(std::string ownership) {
  ownership_ = std::move(ownership);
  UpdateAgentKeepAlive();
  NotifyOverlay();
}

void Space::SetUserInControl(bool in_control, std::string reason) {
  user_in_control_ = in_control;
  user_in_control_reason_ = std::move(reason);
  // Done / Failed stay put. A permission handoff is Need your action.
  // Manual takeover keeps Running; the bar copy changes, the ring holds.
  if (task_status_ != TaskStatus::kDone &&
      task_status_ != TaskStatus::kFailed) {
    if (in_control && !user_in_control_reason_.empty() &&
        user_in_control_reason_ != "manual_takeover") {
      task_status_ = TaskStatus::kNeedAction;
    } else if (!in_control && task_status_ == TaskStatus::kNeedAction) {
      task_status_ = TaskStatus::kRunning;
    } else if (ownership_ == "agent" && task_status_ == TaskStatus::kNone) {
      task_status_ = TaskStatus::kRunning;
    }
  }
  UpdateAgentKeepAlive();
  NotifyOverlay();
}

void Space::SetTaskStatus(TaskStatus status) {
  task_status_ = status;
  UpdateAgentKeepAlive();
  NotifyOverlay();
}

void Space::SetAgentTaskState(std::string state) {
  agent_task_state_ = std::move(state);
  NotifyOverlay();
}

void Space::SetTemporaryAgentTitle(std::string title) {
  temporary_agent_title_ = std::move(title);
  NotifyOverlay();
}

void Space::SetUserRecording(bool recording) {
  if (user_recording_ == recording) {
    return;
  }
  user_recording_ = recording;
  NotifyOverlay();
}

void Space::SetDownloadBehavior(SpaceDownloadBehavior behavior,
                                std::string path) {
  download_behavior_ = behavior;
  explicit_download_path_ = std::move(path);
}

void Space::SetPrivateDownloadDirectory(base::FilePath directory) {
  private_download_directory_ = std::move(directory);
}

void Space::NotifyOverlay() {
  if (overlay_) {
    overlay_->RefreshFromSpace(*this);
  }
}

base::DictValue Space::ToListEntry() const {
  base::DictValue entry;
  entry.Set("id", id_);
  entry.Set("taskId", name_);
  entry.Set("name", name_);
  entry.Set("createdBy", created_by_);
  entry.Set("ownership", ListedOwnership());
  if (!profile_id_.empty()) {
    entry.Set("profileId", profile_id_);
  }
  if (!profile_name_.empty()) {
    entry.Set("profileName", profile_name_);
  }
  base::ListValue titles;
  for (const std::string& t : RecentTabTitles(8)) {
    titles.Append(t);
  }
  entry.Set("recentTabTitles", std::move(titles));
  return entry;
}

std::vector<std::string> Space::RecentTabTitles(size_t max_titles) const {
  std::vector<std::string> out;
  if (browser_) {
    TabStripModel* model = browser_->GetTabStripModel();
    if (!model) {
      return out;
    }
    const int n = model->count();
    for (int i = 0; i < n && out.size() < max_titles; ++i) {
      content::WebContents* contents = model->GetWebContentsAt(i);
      if (!contents) {
        continue;
      }
      std::string title = base::UTF16ToUTF8(contents->GetTitle());
      if (title.empty()) {
        title = contents->GetVisibleURL().spec();
      }
      if (!title.empty()) {
        out.push_back(std::move(title));
      }
    }
    return out;
  }
  for (size_t i = 0; i < parked_tabs_.size() && out.size() < max_titles; ++i) {
    content::WebContents* contents = parked_tabs_[i].contents.get();
    if (!contents) {
      continue;
    }
    std::string title = base::UTF16ToUTF8(contents->GetTitle());
    if (title.empty()) {
      title = contents->GetVisibleURL().spec();
    }
    if (!title.empty()) {
      out.push_back(std::move(title));
    }
  }
  return out;
}

base::ListValue Space::ListTabs() const {
  base::ListValue tabs;
  if (browser_) {
    TabStripModel* model = browser_->GetTabStripModel();
    if (!model) {
      return tabs;
    }
    const int active = model->active_index();
    const int n = model->count();
    for (int i = 0; i < n; ++i) {
      content::WebContents* contents = model->GetWebContentsAt(i);
      if (!contents) {
        continue;
      }
      base::DictValue tab;
      tab.Set("index", i);
      tab.Set("url", contents->GetVisibleURL().spec());
      tab.Set("title", base::UTF16ToUTF8(contents->GetTitle()));
      tab.Set("active", i == active);
      scoped_refptr<content::DevToolsAgentHost> host =
          content::DevToolsAgentHost::GetOrCreateFor(contents);
      tab.Set("targetId", host ? host->GetId() : std::string());
      tabs.Append(std::move(tab));
    }
    return tabs;
  }
  for (size_t i = 0; i < parked_tabs_.size(); ++i) {
    content::WebContents* contents = parked_tabs_[i].contents.get();
    if (!contents) {
      continue;
    }
    base::DictValue tab;
    tab.Set("index", static_cast<int>(i));
    tab.Set("url", contents->GetVisibleURL().spec());
    tab.Set("title", base::UTF16ToUTF8(contents->GetTitle()));
    tab.Set("active", static_cast<int>(i) == parked_active_index_);
    scoped_refptr<content::DevToolsAgentHost> host =
        content::DevToolsAgentHost::GetOrCreateFor(contents);
    tab.Set("targetId", host ? host->GetId() : std::string());
    tabs.Append(std::move(tab));
  }
  return tabs;
}

content::WebContents* Space::ActiveWebContents() const {
  if (browser_) {
    TabStripModel* model = browser_->GetTabStripModel();
    return model ? model->GetActiveWebContents() : nullptr;
  }
  if (!parked_tabs_.empty()) {
    const int idx = std::clamp(
        parked_active_index_, 0, static_cast<int>(parked_tabs_.size()) - 1);
    return parked_tabs_[idx].contents.get();
  }
  return nullptr;
}

void Space::CaptureThumbnail(
    gfx::Size size,
    base::OnceCallback<void(const SkBitmap&)> callback) {
  content::WebContents* contents = ActiveWebContents();
  content::RenderViewHost* render_view_host =
      contents && contents->GetPrimaryMainFrame()
          ? contents->GetPrimaryMainFrame()->GetRenderViewHost()
          : nullptr;
  content::RenderWidgetHost* render_widget_host =
      render_view_host ? render_view_host->GetWidget() : nullptr;
  content::RenderWidgetHostView* view =
      render_widget_host ? render_widget_host->GetView() : nullptr;
  if (!view) {
    // Window already closed or the tab has no live renderer. Report failure
    // (empty bitmap) instead of DCHECK'ing; the overview shows a placeholder.
    std::move(callback).Run(SkBitmap());
    return;
  }
  auto finish = base::BindOnce(
      [](base::WeakPtr<Space> self,
         base::OnceCallback<void(const SkBitmap&)> callback,
         const content::CopyFromSurfaceResult& result) {
        // |self| is null when the Space was erased (closeTaskSpace /
        // deleteSpaces) while the copy was in flight: drop the result.
        SkBitmap bitmap;
        if (self && result.has_value()) {
          bitmap = result->bitmap;
        }
        std::move(callback).Run(bitmap);
      },
      GetWeakPtr(), std::move(callback));
  // CopyFromSurface may answer on the compositor sequence and can fail for
  // hidden/occluded windows (kFrameGone / kTimeout); the caller contract is a
  // single UI-thread callback either way.
  view->CopyFromSurface(
      /*src_rect=*/gfx::Rect(), /*output_size=*/size, base::TimeDelta(),
      base::BindPostTask(content::GetUIThreadTaskRunner({}), std::move(finish)));
}

void Space::UpdateAgentKeepAlive() {
  content::WebContents* target =
      IsAssignedToAgent() ? ActiveWebContents() : nullptr;
  if (target == keepalive_contents_.get()) {
    return;
  }
  agent_keepalive_capture_.RunAndReset();
  keepalive_contents_.reset();
  if (target) {
    agent_keepalive_capture_ = target->IncrementCapturerCount(
        gfx::Size(), /*stay_hidden=*/false, /*stay_awake=*/true,
        /*is_activity=*/true);
    keepalive_contents_ = target->GetWeakPtr();
  }
}

void Space::OnBrowserDidClose(BrowserWindowInterface* browser) {
  if (browser != browser_) {
    return;
  }
  agent_keepalive_capture_.RunAndReset();
  keepalive_contents_.reset();
  if (target_discovery_) {
    target_discovery_->Detach();
  }
  UnwatchBrowserActions(browser_);
  browser_ = nullptr;
  browser_closed_subscription_ = {};
  overlay_ = nullptr;
  close_confirmed_ = false;
  user_control_tracker_.reset();
  if (devtools_client_) {
    devtools_client_->ForceDetachAll();
  }
  SpaceService::GetInstance()->OnSpaceBrowserClosed(id_);
}

}  // namespace browseokay
