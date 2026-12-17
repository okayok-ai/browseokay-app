// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/space/space_service.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

#include "base/auto_reset.h"
#include "base/base64.h"
#include "base/environment.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/agent/ego_messages.h"
#include "chrome/browser/browseokay/download/space_download.h"
#include "chrome/browser/browseokay/handoff/user_control_tracker.h"
#include "chrome/browser/browseokay/snapshot/snapshot_builder.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"
#include "chrome/browser/browseokay/space/space_session_keys.h"
#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"
#include "chrome/browser/browseokay/ui/space_overlay_hooks.h"
#include "chrome/browser/browseokay/ui/space_overlay_view.h"
#if BUILDFLAG(IS_MAC)
#include "chrome/browser/browseokay/ui/space_window_mac.h"
#endif
#include "chrome/grit/generated_resources.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/lifetime/browser_shutdown.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_avatar_icon_util.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/unload_controller.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/core/session_id.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_group.h"
#include "components/viz/common/frame_sinks/copy_output_request.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/mojom/window_show_state.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/compositor/layer.h"
#include "ui/display/screen.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image.h"
#include "ui/snapshot/snapshot.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

std::string ProfileIdForBrowserPtr(BrowserWindowInterface* browser) {
  if (!browser || !browser->GetProfile()) {
    return "Default";
  }
  return browser->GetProfile()
      ->GetOriginalProfile()
      ->GetPath()
      .BaseName()
      .AsUTF8Unsafe();
}

bool IsSpaceEligibleBrowser(BrowserWindowInterface* browser) {
  return browser &&
         browser->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
         browser->GetProfile() && !browser->GetProfile()->IsOffTheRecord();
}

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

bool IsTaskSpace(const Space& space) {
  return space.created_by() == "agent" || space.ownership() == "agent" ||
         space.task_status() != TaskStatus::kNone;
}

bool IsRunningTask(const Space& space) {
  return space.has_live_tabs() &&
         (space.task_status() == TaskStatus::kRunning ||
          space.task_status() == TaskStatus::kNeedAction);
}

constexpr char kDeleteSpacesUsage[] =
    "ego.deleteSpaces(options) expects either {scope: 'all'|'task'} or "
    "{ids: number[]} options.";
constexpr char kGestureUsage[] =
    "ego.showAgentGesture(command) expects { type: 'point', x, y }, "
    "{ type: 'press', x?, y? }, { type: 'scroll', deltaX?, deltaY?, x?, y? }, "
    "{ type: 'write', chars? }, { type: 'key' }, { type: 'think', label } or "
    "{ type: 'outcome', ok }, with finite numbers and x and y given together.";
bool ReadOptionalFinite(const base::DictValue& dict,
                        const char* key,
                        std::optional<double>* out) {
  const base::Value* value = dict.Find(key);
  if (!value) {
    return true;
  }
  double number = 0;
  if (value->is_int()) {
    number = value->GetInt();
  } else if (value->is_double()) {
    number = value->GetDouble();
  } else {
    return false;
  }
  if (!std::isfinite(number)) {
    return false;
  }
  *out = number;
  return true;
}

bool PairPresent(const std::optional<double>& x, const std::optional<double>& y) {
  return x.has_value() == y.has_value();
}

std::string ProfileDisplayName(Profile* profile) {
  std::string name;
  if (profile && g_browser_process && g_browser_process->profile_manager()) {
    ProfileAttributesEntry* entry =
        g_browser_process->profile_manager()
            ->GetProfileAttributesStorage()
            .GetProfileAttributesWithPath(
                profile->GetOriginalProfile()->GetPath());
    if (entry) {
      name = base::UTF16ToUTF8(entry->GetName());
    }
  }
  if (name.empty() || name == "Person 1" || name == "Your Chrome" ||
      name == "Your Chromium" || name == "您的 Chromium" ||
      name == "您的 Browseokay") {
    if (auto env = base::Environment::Create()) {
      if (auto user = env->GetVar("USER"); user && !user->empty()) {
        return *user;
      }
    }
    return "Default";
  }
  return name;
}

std::string EncodeBitmapToDataUrl(const SkBitmap& bitmap) {
  if (bitmap.drawsNothing()) {
    return std::string();
  }
  std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::FastEncodeBGRASkBitmap(bitmap,
                                            /*discard_transparency=*/true);
  if (!png || png->empty()) {
    return std::string();
  }
  std::string data_url = "data:image/png;base64,";
  data_url.append(base::Base64Encode(*png));
  return data_url;
}

ClosedSpaceSnapshot CaptureUndoSnapshot(const Space& space) {
  ClosedSpaceSnapshot snap;
  snap.id = space.id();
  snap.name = space.name();
  snap.ownership = space.ownership();
  snap.profile_id = space.profile_id();
  snap.pinned = space.is_pinned();
  if (space.browser() && space.browser()->GetTabStripModel()) {
    TabStripModel* model = space.browser()->GetTabStripModel();
    snap.active_index = std::max(0, model->active_index());
    for (int i = 0; i < model->count(); ++i) {
      if (content::WebContents* wc = model->GetWebContentsAt(i)) {
        const GURL u = wc->GetVisibleURL();
        if (u.is_valid()) {
          snap.urls.push_back(u.spec());
        }
      }
    }
  } else if (space.has_parked_tabs()) {
    snap.active_index = std::max(0, space.parked_active_index());
    for (const ParkedTab& pt : space.parked_tabs()) {
      if (pt.contents) {
        const GURL u = pt.contents->GetVisibleURL();
        if (u.is_valid()) {
          snap.urls.push_back(u.spec());
        }
      }
    }
  }
  if (snap.urls.empty()) {
    snap.urls.push_back("about:blank");
  }
  return snap;
}

struct TabStripSnapshot {
  TabStripSnapshot() = default;
  ~TabStripSnapshot() = default;
  TabStripSnapshot(TabStripSnapshot&&) = default;
  TabStripSnapshot& operator=(TabStripSnapshot&&) = default;

  std::vector<raw_ptr<content::WebContents>> wcs;
  std::vector<bool> pinned;
  std::vector<int> group_idx;
  std::vector<ParkedTabGroup> groups;
  int active_index = 0;
};

TabStripSnapshot SnapshotTabStripState(TabStripModel* model) {
  TabStripSnapshot snap;
  if (!model) {
    return snap;
  }
  std::unordered_map<tab_groups::TabGroupId, int, tab_groups::TabGroupIdHash>
      gid_to_idx;
  snap.active_index = std::max(0, model->active_index());
  const int count = model->count();
  snap.wcs.reserve(count);
  snap.pinned.reserve(count);
  snap.group_idx.reserve(count);
  for (int i = 0; i < count; ++i) {
    content::WebContents* wc = model->GetWebContentsAt(i);
    snap.wcs.push_back(wc);
    snap.pinned.push_back(model->IsTabPinned(i));
    int g_idx = -1;
    if (std::optional<tab_groups::TabGroupId> gid = model->GetTabGroupForTab(i);
        gid.has_value()) {
      auto git = gid_to_idx.find(*gid);
      if (git != gid_to_idx.end()) {
        g_idx = git->second;
      } else if (TabGroupModel* gm = model->group_model()) {
        if (const TabGroup* tg = gm->GetTabGroup(*gid)) {
          ParkedTabGroup grp;
          grp.visual_data = *tg->visual_data();
          g_idx = static_cast<int>(snap.groups.size());
          snap.groups.push_back(std::move(grp));
          gid_to_idx.emplace(*gid, g_idx);
        }
      }
    }
    snap.group_idx.push_back(g_idx);
  }
  return snap;
}

void ApplyTabStripLayout(TabStripModel* model,
                         const std::vector<content::WebContents*>& wcs,
                         const std::vector<bool>& pinned,
                         const std::vector<int>& group_idx,
                         const std::vector<ParkedTabGroup>& groups,
                         content::WebContents* active_wc) {
  if (!model) {
    return;
  }
  for (size_t i = 0; i < wcs.size(); ++i) {
    if (!pinned[i]) {
      continue;
    }
    if (int idx = model->GetIndexOfWebContents(wcs[i]);
        idx != TabStripModel::kNoTab) {
      model->SetTabPinned(idx, true);
    }
  }
  for (size_t g = 0; g < groups.size(); ++g) {
    std::vector<int> indices;
    for (size_t i = 0; i < wcs.size(); ++i) {
      if (group_idx[i] == static_cast<int>(g)) {
        if (int idx = model->GetIndexOfWebContents(wcs[i]);
            idx != TabStripModel::kNoTab) {
          indices.push_back(idx);
        }
      }
    }
    if (!indices.empty()) {
      std::sort(indices.begin(), indices.end());
      tab_groups::TabGroupId new_gid = model->AddToNewGroup(indices);
      if (TabGroupModel* gm = model->group_model()) {
        if (TabGroup* tg = gm->GetTabGroup(new_gid)) {
          tg->SetVisualData(groups[g].visual_data);
        }
      }
    }
  }
  if (active_wc) {
    if (int act_idx = model->GetIndexOfWebContents(active_wc);
        act_idx != TabStripModel::kNoTab && act_idx != model->active_index()) {
      model->ActivateTabAt(act_idx);
    }
  }
}

}  // namespace

void SpaceService::MarkBrowserRetiring(BrowserWindowInterface* browser) {
  if (!browser || retiring_browsers_.contains(browser)) {
    return;
  }
  retiring_browsers_[browser] = browser->RegisterBrowserDidClose(
      base::BindRepeating(
          [](base::WeakPtr<SpaceService> self,
             BrowserWindowInterface* closed) {
            if (self) {
              self->retiring_browsers_.erase(closed);
            }
          },
          weak_factory_.GetWeakPtr()));
}

ClosedSpaceSnapshot::ClosedSpaceSnapshot() = default;
ClosedSpaceSnapshot::~ClosedSpaceSnapshot() = default;
ClosedSpaceSnapshot::ClosedSpaceSnapshot(const ClosedSpaceSnapshot&) = default;
ClosedSpaceSnapshot::ClosedSpaceSnapshot(ClosedSpaceSnapshot&&) = default;
ClosedSpaceSnapshot& ClosedSpaceSnapshot::operator=(ClosedSpaceSnapshot&&) =
    default;

SpaceCardSnapshot::SpaceCardSnapshot() = default;
SpaceCardSnapshot::~SpaceCardSnapshot() = default;
SpaceCardSnapshot::SpaceCardSnapshot(const SpaceCardSnapshot&) = default;
SpaceCardSnapshot::SpaceCardSnapshot(SpaceCardSnapshot&&) = default;
SpaceCardSnapshot& SpaceCardSnapshot::operator=(SpaceCardSnapshot&&) = default;

struct SpaceService::TemporaryControlLease {
  TemporaryControlLease() = default;
  ~TemporaryControlLease() = default;

  std::string prev_ownership = "user";
  TaskStatus prev_task_status = TaskStatus::kNone;
  bool explicit_session = false;
  bool user_stopped = false;
  base::TimeDelta ttl = base::Milliseconds(1800);
  base::OneShotTimer release_timer;
};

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

std::vector<int> SpaceService::OrderedVisibleSpaceIds() const {
  auto* self = const_cast<SpaceService*>(this);
  self->EnsureClosedSpacesLoaded();
  self->EnsureSpaceOrderLoaded();
  std::vector<int> ids;
  ids.reserve(spaces_.size());
  std::unordered_set<int> seen;
  for (int id : space_order_) {
    const Space* space = FindSpace(id);
    if (space && (space->has_live_tabs() || space->is_pinned()) &&
        seen.insert(id).second) {
      ids.push_back(id);
    }
  }
  for (const auto& [id, space] : spaces_) {
    if (space && (space->has_live_tabs() || space->is_pinned()) &&
        seen.insert(id).second) {
      ids.push_back(id);
    }
  }
  return ids;
}

gfx::Rect SpaceService::StageBoundsForProfile(
    const std::string& profile_id) const {
  auto it = active_stage_bounds_by_profile_.find(profile_id);
  return it != active_stage_bounds_by_profile_.end() ? it->second : gfx::Rect();
}

void SpaceService::SetStageBoundsForProfile(const std::string& profile_id,
                                            const gfx::Rect& bounds) {
  if (!profile_id.empty() && !bounds.IsEmpty()) {
    active_stage_bounds_by_profile_[profile_id] = bounds;
  }
}

BrowserWindowInterface* SpaceService::FindStageBrowserForProfile(
    const std::string& profile_id) const {
  if (profile_id.empty()) {
    return nullptr;
  }
  if (auto it = active_stage_space_id_by_profile_.find(profile_id);
      it != active_stage_space_id_by_profile_.end()) {
    if (const Space* active = FindSpace(it->second);
        active && active->profile_id() == profile_id &&
        !active->is_detached() &&
        active->browser() && active->browser()->GetWindow()) {
      return active->browser();
    }
  }
  for (const auto& [sid, s] : spaces_) {
    if (s && s->profile_id() == profile_id && !s->is_detached() &&
        s->browser() && s->browser()->GetWindow() &&
        s->browser()->GetWindow()->IsVisible()) {
      return s->browser();
    }
  }
  for (const auto& [sid, s] : spaces_) {
    if (s && s->profile_id() == profile_id &&
        !s->is_detached() && s->browser() && s->browser()->GetWindow()) {
      return s->browser();
    }
  }
  return nullptr;
}

bool SpaceService::SwapStageSpace(BrowserWindowInterface* stage_browser,
                                  Space* from_space,
                                  Space* to_space,
                                  bool ensure_ntp_if_empty) {
  if (!stage_browser || !stage_browser->GetTabStripModel() || !to_space ||
      from_space == to_space) {
    return false;
  }
  base::AutoReset<bool> swap_guard(&swapping_stage_, true);
  TabStripModel* model = stage_browser->GetTabStripModel();
  if (from_space && !IsSpacesManagerOpen(stage_browser)) {
    CaptureWindowThumbnail(from_space->id(), stage_browser, base::DoNothing());
  }

  // 1. Snapshot outgoing Space's live WebContents, pinned states, and TabGroups,
  // then detach its stage browser handle before mutating TabStripModel so
  // discovery/close observers don't react to stage transitions.
  const bool was_assigned_to_agent =
      from_space && from_space->IsAssignedToAgent() &&
      !from_space->pending_removal();
  TabStripSnapshot outgoing = SnapshotTabStripState(model);
  if (from_space) {
    from_space->DetachStageBrowser();
  }

  // 2. Insert incoming Space's tabs AT THE END first so TabStripModel::count()
  // never drops to 0.
  int target_active_idx = 0;
  std::vector<ParkedTabGroup> incoming_groups;
  std::vector<content::WebContents*> incoming_wcs;
  std::vector<bool> incoming_pinned;
  std::vector<int> incoming_group_idx;
  if (to_space->browser() && to_space->browser() != stage_browser) {
    BrowserWindowInterface* src_browser = to_space->browser();
    base::WeakPtr<BrowserWindowInterface> src_weak = src_browser->GetWeakPtr();
    TabStripModel* src_model = src_browser->GetTabStripModel();
    TabStripSnapshot incoming = SnapshotTabStripState(src_model);
    MarkBrowserRetiring(src_browser);
    to_space->DetachStageBrowser();
    if (UnloadController* unload = UnloadController::From(src_browser)) {
      unload->set_force_skip_warning_user_on_close(true);
    }
    const int src_count = src_model ? src_model->count() : 0;
    incoming_wcs.reserve(src_count);
    incoming_pinned.reserve(src_count);
    incoming_group_idx.reserve(src_count);
    for (int i = 0; i < src_count; ++i) {
      std::unique_ptr<content::WebContents> moved =
          src_model->DetachWebContentsAtForInsertion(
              0, TabRemovedReason::kInsertedIntoOtherTabStrip);
      if (!moved) {
        continue;
      }
      content::WebContents* wc_ptr = moved.get();
      model->InsertWebContentsAt(model->count(), std::move(moved),
                                 AddTabTypes::ADD_NONE);
      incoming_wcs.push_back(wc_ptr);
      incoming_pinned.push_back(incoming.pinned[i]);
      incoming_group_idx.push_back(incoming.group_idx[i]);
    }
    target_active_idx = incoming.active_index;
    incoming_groups = std::move(incoming.groups);
    if (src_weak && src_weak->GetWindow()) {
      if (src_weak->GetWindow()->IsVisible()) {
        src_weak->GetWindow()->Hide();
      }
      src_weak->GetWindow()->Close();
    }
  } else if (to_space->has_parked_tabs()) {
    std::vector<ParkedTab> incoming =
        to_space->TakeParkedTabs(&target_active_idx, &incoming_groups);
    incoming_wcs.reserve(incoming.size());
    incoming_pinned.reserve(incoming.size());
    incoming_group_idx.reserve(incoming.size());
    for (ParkedTab& pt : incoming) {
      if (!pt.contents) {
        continue;
      }
      content::WebContents* wc_ptr = pt.contents.get();
      model->InsertWebContentsAt(model->count(), std::move(pt.contents),
                                 AddTabTypes::ADD_NONE);
      incoming_wcs.push_back(wc_ptr);
      incoming_pinned.push_back(pt.pinned);
      incoming_group_idx.push_back(pt.group_index);
    }
  }
  if (incoming_wcs.empty() && ensure_ntp_if_empty) {
    NavigateParams blank(stage_browser, GURL("chrome://newtab/"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::kNewBackgroundTab;
    blank.window_action = NavigateParams::WindowAction::kNoAction;
    Navigate(&blank);
    if (blank.navigated_or_inserted_contents) {
      incoming_wcs.push_back(blank.navigated_or_inserted_contents);
      incoming_pinned.push_back(false);
      incoming_group_idx.push_back(-1);
    }
  }

  if (incoming_wcs.empty()) {
    // Rollback: keep current tabs and restore from_space stage binding.
    if (from_space) {
      from_space->AttachBrowser(stage_browser);
      if (SpaceOverlayView* overlay = FindOverlayForBrowser(stage_browser)) {
        overlay->SetSpaceId(from_space->id());
        from_space->SetOverlay(overlay);
      }
    }
    return false;
  }

  const int clamped_act =
      std::clamp(target_active_idx, 0, static_cast<int>(incoming_wcs.size()) - 1);
  content::WebContents* target_active_wc = incoming_wcs[clamped_act];
  if (int act_idx = model->GetIndexOfWebContents(target_active_wc);
      act_idx != TabStripModel::kNoTab) {
    model->ActivateTabAt(act_idx);
  }

  // 3. Detach all outgoing tabs cleanly into |parked|.
  std::vector<ParkedTab> parked;
  parked.reserve(outgoing.wcs.size());
  for (size_t i = 0; i < outgoing.wcs.size(); ++i) {
    int idx = model->GetIndexOfWebContents(outgoing.wcs[i]);
    if (idx == TabStripModel::kNoTab || model->count() <= 1) {
      continue;
    }
    std::unique_ptr<content::WebContents> detached_wc =
        model->DetachWebContentsAtForInsertion(
            idx, TabRemovedReason::kInsertedIntoOtherTabStrip);
    if (!detached_wc) {
      continue;
    }
    if (!was_assigned_to_agent) {
      detached_wc->WasHidden();
    }
    ParkedTab pt;
    pt.contents = std::move(detached_wc);
    pt.pinned = outgoing.pinned[i];
    pt.group_index = outgoing.group_idx[i];
    parked.push_back(std::move(pt));
  }
  if (from_space) {
    bool moved_to_bg = false;
    if (was_assigned_to_agent && !parked.empty()) {
      Profile* profile = stage_browser->GetProfile();
      if (profile) {
        BrowserWindowCreateParams create_params(profile,
                                                /*from_user_gesture=*/false);
        create_params.should_trigger_session_restore = false;
        create_params.omit_from_session_restore = false;
        create_params.initial_show_state =
            ui::mojom::WindowShowState::kInactive;
        if (const gfx::Rect stage_bounds =
                StageBoundsForProfile(from_space->profile_id());
            !stage_bounds.IsEmpty()) {
          create_params.initial_bounds = stage_bounds;
        }
        BrowserWindowInterface* bg_browser =
            CreateBrowserWindow(std::move(create_params));
        if (bg_browser && bg_browser->GetTabStripModel()) {
          TabStripModel* bg_model = bg_browser->GetTabStripModel();
          std::vector<content::WebContents*> bg_wcs;
          std::vector<bool> bg_pinned;
          std::vector<int> bg_group_idx;
          bg_wcs.reserve(parked.size());
          bg_pinned.reserve(parked.size());
          bg_group_idx.reserve(parked.size());
          for (ParkedTab& pt : parked) {
            if (!pt.contents) {
              continue;
            }
            content::WebContents* wc_ptr = pt.contents.get();
            bg_model->InsertWebContentsAt(bg_model->count(),
                                          std::move(pt.contents),
                                          AddTabTypes::ADD_NONE);
            bg_wcs.push_back(wc_ptr);
            bg_pinned.push_back(pt.pinned);
            bg_group_idx.push_back(pt.group_index);
          }
          if (!bg_wcs.empty()) {
            const int old_act =
                std::clamp(outgoing.active_index, 0,
                           static_cast<int>(bg_wcs.size()) - 1);
            ApplyTabStripLayout(bg_model, bg_wcs, bg_pinned, bg_group_idx,
                                outgoing.groups, bg_wcs[old_act]);
            from_space->AttachBrowser(bg_browser);
            moved_to_bg = true;
          } else if (ui::BaseWindow* win = bg_browser->GetWindow()) {
            win->Close();
          }
        }
      }
    }
    if (!moved_to_bg) {
      from_space->SetParkedTabs(std::move(parked), outgoing.active_index,
                                std::move(outgoing.groups));
      RememberClosedSpace(*from_space);
    }
  }

  // 4. Restore pinned state, TabGroups, and active tab for incoming Space.
  ApplyTabStripLayout(model, incoming_wcs, incoming_pinned, incoming_group_idx,
                      incoming_groups, target_active_wc);

  // 5. Rebind incoming Space <-> Browser & SpaceOverlayView.
  to_space->AttachBrowser(stage_browser);
  if (SpaceOverlayView* overlay = FindOverlayForBrowser(stage_browser)) {
    overlay->SetSpaceId(to_space->id());
    to_space->SetOverlay(overlay);
  }
  active_stage_space_id_by_profile_[to_space->profile_id()] = to_space->id();
  RemoveClosedRecord(*to_space);
  PersistSpace(*to_space);
  return true;
}

bool SpaceService::HasVisibleStageSpaceForProfile(
    const std::string& profile_id,
    BrowserWindowInterface* exclude_browser) const {
  if (profile_id.empty()) {
    return false;
  }
  for (const auto& [id, space] : spaces_) {
    if (space && space->profile_id() == profile_id && !space->is_detached() &&
        space->browser() && space->browser() != exclude_browser &&
        space->browser()->GetWindow() &&
        space->browser()->GetWindow()->IsVisible()) {
      return true;
    }
  }
  return false;
}

void SpaceService::SyncStageForProfile(const std::string& profile_id,
                                       int preferred_space_id,
                                       bool activate_active,
                                       int keep_prewarmed_space_id) {
  if (profile_id.empty() || browser_shutdown::HasShutdownStarted() ||
      browser_shutdown::IsTryingToQuit() ||
      (g_browser_process && g_browser_process->IsShuttingDown())) {
    return;
  }

  auto is_valid_stage = [&](int sid) -> bool {
    if (sid <= 0) {
      return false;
    }
    const Space* s = FindSpace(sid);
    return s && s->profile_id() == profile_id && !s->is_detached() &&
           s->browser() && s->browser()->GetWindow();
  };

  int active_id = 0;
  if (is_valid_stage(preferred_space_id)) {
    active_id = preferred_space_id;
  } else {
    auto it = active_stage_space_id_by_profile_.find(profile_id);
    if (it != active_stage_space_id_by_profile_.end() &&
        is_valid_stage(it->second)) {
      active_id = it->second;
    }
  }
  if (active_id == 0) {
    for (const auto& [sid, s] : spaces_) {
      if (is_valid_stage(sid) && sid != keep_prewarmed_space_id &&
          s->browser()->GetWindow()->IsVisible()) {
        active_id = sid;
        break;
      }
    }
  }
  if (active_id == 0) {
    for (int sid : OrderedVisibleSpaceIdsForProfile(profile_id)) {
      if (is_valid_stage(sid) && sid != keep_prewarmed_space_id) {
        active_id = sid;
        break;
      }
    }
  }
  if (active_id == 0) {
    for (const auto& [sid, s] : spaces_) {
      if (is_valid_stage(sid)) {
        active_id = sid;
        break;
      }
    }
  }
  if (active_id == 0) {
    active_stage_space_id_by_profile_.erase(profile_id);
    return;
  }

  active_stage_space_id_by_profile_[profile_id] = active_id;

  Space* active_space = FindSpace(active_id);
  ui::BaseWindow* active_win = active_space->browser()->GetWindow();
  const gfx::Rect stage_bounds = StageBoundsForProfile(profile_id);
  if (!stage_bounds.IsEmpty() && !active_win->IsFullscreen() &&
      active_win->GetBounds() != stage_bounds) {
    active_win->SetBounds(stage_bounds);
  }
  if (activate_active) {
    active_win->Show();
    active_win->Activate();
  } else if (!active_win->IsVisible() && !active_win->IsMinimized()) {
    active_win->ShowInactive();
  }

  for (const auto& [sid, s] : spaces_) {
    if (!s || sid == active_id || sid == keep_prewarmed_space_id ||
        s->profile_id() != profile_id || s->is_detached() || !s->browser() ||
        !s->browser()->GetWindow()) {
      continue;
    }
    ui::BaseWindow* other_win = s->browser()->GetWindow();
    if (other_win->IsVisible() && !other_win->IsFullscreen()) {
      if (!IsSpacesManagerOpen(s->browser())) {
        CaptureWindowThumbnail(sid, s->browser(), base::DoNothing());
      }
      HideSpacesManager(s->browser(), /*animate=*/false);
      other_win->Hide();
    }
    s->UpdateAgentKeepAlive();
  }
}

void SpaceService::AdoptOpenBrowsersForProfile(const std::string& profile_id) {
  if (swapping_stage_ || profile_id.empty() ||
      !GlobalBrowserCollection::GetInstance()) {
    return;
  }
  std::vector<BrowserWindowInterface*> candidates;
  GlobalBrowserCollection::GetInstance()->ForEach(
      [&](BrowserWindowInterface* browser) {
        if (!browser ||
            browser->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
            !browser->GetProfile() ||
            browser->GetProfile()->IsOffTheRecord()) {
          return true;
        }
        if (!browser->GetWindow() || !browser->GetWindow()->IsVisible() ||
            retiring_browsers_.contains(browser) ||
            !browser->GetTabStripModel() ||
            browser->GetTabStripModel()->empty()) {
          return true;
        }
        if (ProfileIdForBrowserPtr(browser) != profile_id) {
          return true;
        }
        if (!FindSpaceByBrowser(browser)) {
          candidates.push_back(browser);
        }
        return true;
      },
      BrowserCollection::Order::kCreation);

  for (BrowserWindowInterface* browser : candidates) {
    EnsureBrowserIsSpace(browser);
  }
}

std::vector<int> SpaceService::OrderedVisibleSpaceIdsForProfile(
    const std::string& profile_id) const {
  std::vector<int> out;
  for (int id : OrderedVisibleSpaceIds()) {
    const Space* space = FindSpace(id);
    if (space && space->profile_id() == profile_id) {
      out.push_back(id);
    }
  }
  return out;
}

std::vector<SpaceCardSnapshot> SpaceService::SpaceCardSnapshots() const {
  std::vector<SpaceCardSnapshot> cards;
  const std::vector<int> ids = OrderedVisibleSpaceIds();
  cards.reserve(ids.size());
  for (int id : ids) {
    const Space* space = FindSpace(id);
    if (!space) {
      continue;
    }
    SpaceCardSnapshot card;
    card.id = id;
    card.name = space->name();
    card.task_status = space->task_status();
    card.ownership = space->ownership();
    card.user_in_control = space->user_in_control();
    card.agent_task_state = space->agent_task_state();
    card.pinned = space->is_pinned();
    card.detached = space->is_detached();
    card.window_open = space->has_live_tabs();
    card.profile_id = space->profile_id();
    card.profile_name = space->profile_name();
    if (space->browser() && space->browser()->GetTabStripModel()) {
      TabStripModel* model = space->browser()->GetTabStripModel();
      card.tab_count = model->count();
      const int active_idx = model->active_index();
      for (int i = 0; i < model->count(); ++i) {
        if (content::WebContents* wc = model->GetWebContentsAt(i)) {
          SpaceTabSnapshot tab;
          tab.index = i;
          tab.url = wc->GetVisibleURL().spec();
          const std::string title = base::UTF16ToUTF8(wc->GetTitle());
          tab.title = title.empty() ? tab.url : title;
          tab.active = (i == active_idx);
          card.tabs.push_back(std::move(tab));
        }
      }
      if (content::WebContents* active = model->GetActiveWebContents()) {
        card.active_title = base::UTF16ToUTF8(active->GetTitle());
        card.active_url = active->GetVisibleURL().spec();
      }
    } else if (space->has_parked_tabs()) {
      const auto& ptabs = space->parked_tabs();
      card.tab_count = static_cast<int>(ptabs.size());
      const int active_idx =
          std::clamp(space->parked_active_index(), 0,
                     std::max(0, static_cast<int>(ptabs.size()) - 1));
      for (size_t i = 0; i < ptabs.size(); ++i) {
        if (content::WebContents* wc = ptabs[i].contents.get()) {
          SpaceTabSnapshot tab;
          tab.index = static_cast<int>(i);
          tab.url = wc->GetVisibleURL().spec();
          const std::string title = base::UTF16ToUTF8(wc->GetTitle());
          tab.title = title.empty() ? tab.url : title;
          tab.active = (static_cast<int>(i) == active_idx);
          card.tabs.push_back(std::move(tab));
        }
      }
      if (content::WebContents* active = space->ActiveWebContents()) {
        card.active_title = base::UTF16ToUTF8(active->GetTitle());
        card.active_url = active->GetVisibleURL().spec();
      }
    }
    cards.push_back(std::move(card));
  }
  return cards;
}

std::vector<SpaceCardSnapshot> SpaceService::SpaceCardSnapshotsForProfile(
    const std::string& profile_id) const {
  std::vector<SpaceCardSnapshot> all = SpaceCardSnapshots();
  std::vector<SpaceCardSnapshot> filtered;
  for (SpaceCardSnapshot& card : all) {
    if (card.profile_id == profile_id) {
      filtered.push_back(std::move(card));
    }
  }
  return filtered;
}

std::vector<OtherProfileRunningSummary> SpaceService::OtherProfilesRunningAgents(
    const std::string& exclude_profile_id) const {
  std::map<std::string, OtherProfileRunningSummary> by_profile;
  for (const auto& [id, space] : spaces_) {
    if (!space || space->profile_id() == exclude_profile_id) {
      continue;
    }
    if (space->has_live_tabs() && space->ownership() == "agent" &&
        (space->task_status() == TaskStatus::kRunning ||
         space->task_status() == TaskStatus::kNeedAction)) {
      OtherProfileRunningSummary& entry = by_profile[space->profile_id()];
      entry.profile_id = space->profile_id();
      if (entry.profile_name.empty()) {
        entry.profile_name = space->profile_name().empty()
                                 ? space->profile_id()
                                 : space->profile_name();
      }
      entry.running_count += 1;
    }
  }
  std::vector<OtherProfileRunningSummary> out;
  out.reserve(by_profile.size());
  for (auto& [pid, summary] : by_profile) {
    out.push_back(std::move(summary));
  }
  return out;
}

void SpaceService::ShowSpace(int id) {
  EnsureClosedSpacesLoaded();
  Space* space = FindSpace(id);
  if (!space) {
    return;
  }
  EnsureSpaceWindow(space, /*activate=*/true);
}

Space* SpaceService::EnsureBrowserIsSpace(BrowserWindowInterface* browser) {
  if (!IsSpaceEligibleBrowser(browser)) {
    return nullptr;
  }
  if (Space* existing = FindSpaceByBrowser(browser)) {
    return existing;
  }
  if (swapping_stage_ || retiring_browsers_.contains(browser) ||
      !browser->GetTabStripModel() || browser->GetTabStripModel()->empty()) {
    return nullptr;
  }
  Profile* profile = browser->GetProfile();
  const std::string profile_basename =
      profile ? profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe()
              : std::string("Default");
  const bool should_detach =
      browser->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
      (!profile || !profile->IsOffTheRecord()) && browser->GetWindow() &&
      browser->GetWindow()->IsVisible() &&
      HasVisibleStageSpaceForProfile(profile_basename, browser);
  std::string name = "Space";
  if (IsNameInUse(name, std::nullopt)) {
    for (int n = 2; n < 10000; ++n) {
      name = "Space " + base::NumberToString(n);
      if (!IsNameInUse(name, std::nullopt)) {
        break;
      }
    }
  }
  const int id = next_id_++;
  Space* raw = RegisterSpace(id, std::move(name), /*created_by=*/"user",
                             /*ownership=*/"user", profile_basename,
                             ProfileDisplayName(profile), browser);
  if (SpaceOverlayView* overlay = FindOverlayForBrowser(browser)) {
    overlay->SetSpaceId(raw->id());
    raw->SetOverlay(overlay);
  }
  if (raw && should_detach) {
    raw->SetDetached(true);
    NotifySpacesChanged();
  } else if (raw && !raw->is_detached() && browser->GetWindow() &&
             browser->GetWindow()->IsVisible() &&
             !active_stage_space_id_by_profile_.contains(profile_basename)) {
    active_stage_space_id_by_profile_[profile_basename] = raw->id();
  }
  return raw;
}

int SpaceService::ActiveAgentTaskCount() const {
  int count = 0;
  for (const auto& [id, space] : spaces_) {
    if (space && space->has_live_tabs() && space->ownership() == "agent" &&
        (space->task_status() == TaskStatus::kRunning ||
         space->task_status() == TaskStatus::kNeedAction)) {
      ++count;
    }
  }
  return count;
}

int SpaceService::ActiveAgentTaskCountForProfile(
    const std::string& profile_id) const {
  int count = 0;
  for (const auto& [id, space] : spaces_) {
    if (space && space->profile_id() == profile_id &&
        space->has_live_tabs() && space->ownership() == "agent" &&
        (space->task_status() == TaskStatus::kRunning ||
         space->task_status() == TaskStatus::kNeedAction)) {
      ++count;
    }
  }
  return count;
}

std::string SpaceService::GetCachedThumbnail(int space_id) const {
  const Space* space = FindSpace(space_id);
  return space ? space->cached_thumbnail() : std::string();
}

void SpaceService::CaptureWindowThumbnail(
    int space_id,
    BrowserWindowInterface* browser,
    base::OnceCallback<void(const std::string&)> callback) {
  Space* space = FindSpace(space_id);
  if (!browser && space) {
    browser = space->browser();
  }
  if (!browser || !browser->GetWindow()) {
    std::move(callback).Run(space ? space->cached_thumbnail() : std::string());
    return;
  }
  ui::BaseWindow* window = browser->GetWindow();
  // Hidden windows cannot be grabbed cleanly; reuse cached snapshot
  // (which we always refresh before hiding a Space).
  if (!window->IsVisible()) {
    if (space && !space->cached_thumbnail().empty()) {
      std::move(callback).Run(space->cached_thumbnail());
      return;
    }
    if (space) {
      space->CaptureThumbnail(
          gfx::Size(640, 400),
          base::BindOnce(
              [](base::WeakPtr<SpaceService> self, int id,
                 base::OnceCallback<void(const std::string&)> cb,
                 const SkBitmap& bitmap) {
                std::string url = EncodeBitmapToDataUrl(bitmap);
                if (self && !url.empty()) {
                  if (Space* s = self->FindSpace(id)) {
                    s->SetCachedThumbnail(url);
                  }
                }
                std::move(cb).Run(url);
              },
              weak_factory_.GetWeakPtr(), space_id, std::move(callback)));
      return;
    }
    std::move(callback).Run(std::string());
    return;
  }

  // If the Spaces overview is currently covering this window, return cached
  // full-window snapshot if present; otherwise capture the underlying page
  // surface via CopyFromSurface (which is unaffected by the overlay).
  if (IsSpacesManagerOpen(browser)) {
    if (space && !space->cached_thumbnail().empty()) {
      std::move(callback).Run(space->cached_thumbnail());
      return;
    }
    if (space && space->browser()) {
      space->CaptureThumbnail(
          gfx::Size(640, 400),
          base::BindOnce(
              [](base::WeakPtr<SpaceService> svc, int sid,
                 base::OnceCallback<void(const std::string&)> done,
                 const SkBitmap& bitmap) {
                std::string encoded = EncodeBitmapToDataUrl(bitmap);
                if (svc && !encoded.empty()) {
                  if (Space* sp = svc->FindSpace(sid)) {
                    sp->SetCachedThumbnail(encoded);
                  }
                }
                std::move(done).Run(encoded);
              },
              weak_factory_.GetWeakPtr(), space_id, std::move(callback)));
      return;
    }
    std::move(callback).Run(std::string());
    return;
  }

  // Prefer Chromium's internal Viz root-layer CopyOutputRequest: captures the
  // full composited browser window (tabstrip + toolbar + bookmarks + Island
  // webpage) in ~10ms with zero macOS Screen Recording permission needed.
  if (SpaceOverlayView* ov = FindOverlayForBrowser(browser);
      ov && ov->GetWidget() && ov->GetWidget()->GetLayer()) {
    ui::Layer* root_layer = ov->GetWidget()->GetLayer();
    const gfx::Size layer_size = root_layer->size();
    if (layer_size.width() > 32 && layer_size.height() > 32) {
      constexpr int kOutW = 1280;
      const int kOutH = std::max(
          2, (kOutW * layer_size.height() / layer_size.width()) & ~1);
      auto req = std::make_unique<viz::CopyOutputRequest>(
          viz::CopyOutputRequest::ResultFormat::RGBA,
          viz::CopyOutputRequest::ResultDestination::kSystemMemory,
          base::BindOnce(
              [](base::WeakPtr<SpaceService> self, int id,
                 base::OnceCallback<void(const std::string&)> cb,
                 std::unique_ptr<viz::CopyOutputResult> result) {
                std::string url;
                if (result && !result->IsEmpty()) {
                  auto scoped = result->ScopedAccessSkBitmap();
                  url = EncodeBitmapToDataUrl(scoped.bitmap());
                }
                if (!self) {
                  std::move(cb).Run(url);
                  return;
                }
                Space* s = self->FindSpace(id);
                if (!url.empty()) {
                  if (s) {
                    s->SetCachedThumbnail(url);
                  }
                  std::move(cb).Run(url);
                  return;
                }
                if (s && s->browser()) {
                  s->CaptureThumbnail(
                      gfx::Size(640, 400),
                      base::BindOnce(
                          [](base::WeakPtr<SpaceService> svc, int sid,
                             base::OnceCallback<void(const std::string&)> done,
                             const SkBitmap& bitmap) {
                            std::string encoded = EncodeBitmapToDataUrl(bitmap);
                            if (svc) {
                              if (Space* sp = svc->FindSpace(sid)) {
                                if (!encoded.empty()) {
                                  sp->SetCachedThumbnail(encoded);
                                } else {
                                  encoded = sp->cached_thumbnail();
                                }
                              }
                            }
                            std::move(done).Run(encoded);
                          },
                          self, id, std::move(cb)));
                  return;
                }
                std::move(cb).Run(s ? s->cached_thumbnail() : std::string());
              },
              weak_factory_.GetWeakPtr(), space_id, std::move(callback)));
      req->set_area(gfx::Rect(layer_size));
      req->SetScaleRatio(
          gfx::Vector2d(layer_size.width(), layer_size.height()),
          gfx::Vector2d(kOutW, kOutH));
      req->set_result_selection(gfx::Rect(0, 0, kOutW, kOutH));
      req->set_result_task_runner(
          base::SequencedTaskRunner::GetCurrentDefault());
      root_layer->RequestCopyOfOutput(std::move(req));
      return;
    }
  }

  const gfx::Rect bounds = window->GetBounds();
  if (bounds.IsEmpty()) {
    std::move(callback).Run(space ? space->cached_thumbnail() : std::string());
    return;
  }

  ui::GrabWindowSnapshotAndScale(
      window->GetNativeWindow(), gfx::Rect(bounds.size()), gfx::Size(1280, 800),
      base::BindOnce(
          [](base::WeakPtr<SpaceService> self, int id,
             base::OnceCallback<void(const std::string&)> cb,
             gfx::Image image) {
            std::string url;
            if (!image.IsEmpty()) {
              url = EncodeBitmapToDataUrl(image.AsBitmap());
            }
            if (!self) {
              std::move(cb).Run(url);
              return;
            }
            Space* s = self->FindSpace(id);
            if (!url.empty()) {
              if (s) {
                s->SetCachedThumbnail(url);
              }
              std::move(cb).Run(url);
              return;
            }
            if (s && s->browser()) {
              s->CaptureThumbnail(
                  gfx::Size(640, 400),
                  base::BindOnce(
                      [](base::WeakPtr<SpaceService> svc, int sid,
                         base::OnceCallback<void(const std::string&)> done,
                         const SkBitmap& bitmap) {
                        std::string encoded = EncodeBitmapToDataUrl(bitmap);
                        if (svc) {
                          if (Space* sp = svc->FindSpace(sid)) {
                            if (!encoded.empty()) {
                              sp->SetCachedThumbnail(encoded);
                            } else {
                              encoded = sp->cached_thumbnail();
                            }
                          }
                        }
                        std::move(done).Run(encoded);
                      },
                      self, id, std::move(cb)));
              return;
            }
            std::move(cb).Run(s ? s->cached_thumbnail() : std::string());
          },
          weak_factory_.GetWeakPtr(), space_id, std::move(callback)));
}

void SpaceService::PrepareSpaceSwitch(BrowserWindowInterface* from_browser,
                                      int target_id) {
  EnsureClosedSpacesLoaded();
  Space* target = FindSpace(target_id);
  if (!target || !from_browser || !from_browser->GetWindow()) {
    return;
  }
  Space* from_space = EnsureBrowserIsSpace(from_browser);
  const gfx::Rect stage_bounds = from_browser->GetWindow()->GetBounds();
  if ((!from_space || !from_space->is_detached()) && !stage_bounds.IsEmpty()) {
    SetStageBoundsForProfile(ProfileIdForBrowserPtr(from_browser), stage_bounds);
  }
  if (target->browser() == from_browser || target->is_detached() ||
      (from_space && from_space->is_detached())) {
    return;
  }
  BrowserWindowInterface* target_browser =
      EnsureSpaceWindow(target, /*activate=*/false);
  if (!target_browser || !target_browser->GetWindow()) {
    return;
  }
  HideSpacesManager(target_browser, /*animate=*/false);
  ui::BaseWindow* target_win = target_browser->GetWindow();
  const gfx::Rect resolved_bounds = StageBoundsForProfile(target->profile_id());
  if (!resolved_bounds.IsEmpty() && !target_win->IsFullscreen()) {
    target_win->SetBounds(resolved_bounds);
  }
  target_win->ShowInactive();
#if BUILDFLAG(IS_MAC)
  OrderSpaceWindowBehind(target_win->GetNativeWindow(),
                         from_browser->GetWindow()->GetNativeWindow(),
                         resolved_bounds);
#endif
}

void SpaceService::SwitchToSpaceFrom(BrowserWindowInterface* from_browser,
                                     int target_id) {
  SwitchToSpaceInternal(from_browser, target_id, /*keep_overview_open=*/false);
}

void SpaceService::SwitchSpaceInPlace(BrowserWindowInterface* from_browser,
                                      int target_id) {
  SwitchToSpaceInternal(from_browser, target_id, /*keep_overview_open=*/true);
}

void SpaceService::SwitchToSpaceInternal(BrowserWindowInterface* from_browser,
                                         int target_id,
                                         bool keep_overview_open) {
  EnsureClosedSpacesLoaded();
  Space* target = FindSpace(target_id);
  if (!target) {
    if (from_browser && !keep_overview_open) {
      HideSpacesManager(from_browser);
    }
    return;
  }
  Space* from_space = from_browser ? EnsureBrowserIsSpace(from_browser) : nullptr;
  const std::string target_profile_id = target->profile_id();
  if (from_browser && from_browser->GetWindow() &&
      (!from_space || !from_space->is_detached()) &&
      ProfileIdForBrowserPtr(from_browser) == target_profile_id) {
    SetStageBoundsForProfile(target_profile_id,
                             from_browser->GetWindow()->GetBounds());
  }
  if (target->browser() == from_browser && from_browser != nullptr) {
    if (!keep_overview_open) {
      HideSpacesManager(from_browser);
    }
    if (!target->is_detached()) {
      SyncStageForProfile(target_profile_id, target->id(),
                          /*activate_active=*/true);
    } else if (from_browser->GetWindow()) {
      from_browser->GetWindow()->Show();
      from_browser->GetWindow()->Activate();
    }
    NotifySpacesChanged();
    return;
  }

  if (target->is_detached()) {
    if (from_browser) {
      HideSpacesManager(from_browser, /*animate=*/false);
    }
    BrowserWindowInterface* target_browser =
        EnsureSpaceWindow(target, /*activate=*/true);
    if (target_browser) {
      HideSpacesManager(target_browser, /*animate=*/false);
      if (target_browser->GetWindow()) {
        target_browser->GetWindow()->Show();
        target_browser->GetWindow()->Activate();
      }
      if (content::WebContents* active = target->ActiveWebContents()) {
        active->Focus();
      }
    }
    NotifySpacesChanged();
    return;
  }

  // Single-window multi-Space: if target is non-detached (user Space parked/closed
  // or Agent TaskSpace running in a background window) and its profile already
  // has a stage window, swap tabs in-place inside that single OS window.
  if (!target->is_detached()) {
    BrowserWindowInterface* stage_browser =
        (from_browser && from_space && !from_space->is_detached() &&
         ProfileIdForBrowserPtr(from_browser) == target_profile_id)
            ? from_browser
            : FindStageBrowserForProfile(target_profile_id);
    if (stage_browser && target->browser() != stage_browser) {
      Space* stage_space = FindSpaceByBrowser(stage_browser);
      if (SwapStageSpace(stage_browser, stage_space, target,
                         /*ensure_ntp_if_empty=*/true)) {
        if (from_browser && from_browser != stage_browser) {
          HideSpacesManager(from_browser, /*animate=*/false);
        }
        if (!keep_overview_open) {
          HideSpacesManager(stage_browser, /*animate=*/false);
        }
        SyncStageForProfile(target_profile_id, target->id(),
                            /*activate_active=*/true);
        if (!keep_overview_open) {
          if (content::WebContents* active = target->ActiveWebContents()) {
            active->Focus();
          }
        }
        NotifySpacesChanged();
        return;
      }
    }
  }

  BrowserWindowInterface* target_browser =
      EnsureSpaceWindow(target, /*activate=*/false);
  if (!target_browser) {
    if (from_browser && !keep_overview_open) {
      HideSpacesManager(from_browser);
    }
    return;
  }
  HideSpacesManager(target_browser, /*animate=*/false);
  if (from_browser && from_browser != target_browser) {
    HideSpacesManager(from_browser, /*animate=*/false);
  }
  SyncStageForProfile(target_profile_id, target->id(), /*activate_active=*/true);
  if (content::WebContents* active = target->ActiveWebContents()) {
    active->Focus();
  }
  NotifySpacesChanged();
}

void SpaceService::CreateUserSpaceInPlace(
    BrowserWindowInterface* from_browser,
    const std::optional<std::string>& profile_id) {
  if (!from_browser) {
    CreateUserSpaceFrom(from_browser, profile_id);
    return;
  }
  Space* from_space = EnsureBrowserIsSpace(from_browser);
  const std::string from_pid = ProfileIdForBrowserPtr(from_browser);
  const std::string target_pid =
      (profile_id.has_value() && !profile_id->empty()) ? *profile_id : from_pid;
  if (target_pid != from_pid || !from_space || from_space->is_detached()) {
    CreateUserSpaceFrom(from_browser, profile_id);
    return;
  }
  Profile* profile = from_browser->GetProfile();
  if (!profile) {
    CreateUserSpaceFrom(from_browser, profile_id);
    return;
  }
  std::string name = "Space";
  if (IsNameInUse(name, std::nullopt)) {
    for (int n = 2; n < 10000; ++n) {
      name = "Space " + base::NumberToString(n);
      if (!IsNameInUse(name, std::nullopt)) {
        break;
      }
    }
  }
  const std::string profile_basename =
      profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
  const int id = next_id_++;
  Space* created =
      RegisterSpace(id, std::move(name), /*created_by=*/"user",
                    /*ownership=*/"user", profile_basename,
                    ProfileDisplayName(profile), nullptr);
  if (!created || !SwapStageSpace(from_browser, from_space, created,
                                    /*ensure_ntp_if_empty=*/true)) {
    spaces_.erase(id);
    EraseSpaceFromOrder(id);
    CreateUserSpaceFrom(from_browser, profile_id);
    return;
  }
  NotifySpacesChanged();
}

void SpaceService::ToggleSpaceDetached(BrowserWindowInterface* host_browser,
                                       int space_id) {
  EnsureClosedSpacesLoaded();
  Space* space = FindSpace(space_id);
  if (!space) {
    return;
  }
  if (!space->is_detached()) {
    space->SetDetached(true);
    auto active_it = active_stage_space_id_by_profile_.find(space->profile_id());
    if (active_it != active_stage_space_id_by_profile_.end() &&
        active_it->second == space_id) {
      active_stage_space_id_by_profile_.erase(active_it);
    }
    gfx::Rect host_bounds;
    if (host_browser && host_browser->GetWindow()) {
      host_bounds = host_browser->GetWindow()->GetBounds();
      SetStageBoundsForProfile(ProfileIdForBrowserPtr(host_browser),
                               host_bounds);
    }
    BrowserWindowInterface* win_browser =
        EnsureSpaceWindow(space, /*activate=*/true);
    if (host_browser && host_browser != win_browser) {
      HideSpacesManager(host_browser, /*animate=*/false);
      if (win_browser && win_browser->GetWindow()) {
        gfx::Rect wb = win_browser->GetWindow()->GetBounds();
        if (wb.IsEmpty() || wb == host_bounds) {
          if (!host_bounds.IsEmpty()) {
            wb = host_bounds;
            wb.Offset(36, 28);
            const gfx::Rect work =
                display::Screen::Get()->GetDisplayMatching(host_bounds).work_area();
            if (!work.IsEmpty()) {
              wb.AdjustToFit(work);
            }
            win_browser->GetWindow()->SetBounds(wb);
          }
        }
        win_browser->GetWindow()->Show();
        win_browser->GetWindow()->Activate();
      }
    } else if (host_browser) {
      HideSpacesManager(host_browser, /*animate=*/true);
      if (host_browser->GetWindow()) {
        host_browser->GetWindow()->Show();
        host_browser->GetWindow()->Activate();
      }
    }
    SyncStageForProfile(space->profile_id(), /*preferred_space_id=*/0,
                        /*activate_active=*/false);
    NotifySpacesChanged();
    return;
  }

  space->SetDetached(false);
  if (host_browser) {
    if (host_browser == space->browser()) {
      HideSpacesManager(host_browser, /*animate=*/true);
      if (host_browser->GetWindow()) {
        SetStageBoundsForProfile(space->profile_id(),
                                 host_browser->GetWindow()->GetBounds());
      }
      SyncStageForProfile(space->profile_id(), space_id,
                          /*activate_active=*/true);
    } else {
      SwitchToSpaceFrom(host_browser, space_id);
      return;
    }
  }
  NotifySpacesChanged();
}

void SpaceService::FocusProfileWindow(const std::string& profile_id) {
  if (profile_id.empty()) {
    return;
  }
  AdoptOpenBrowsersForProfile(profile_id);
  Space* best_space = nullptr;
  for (const auto& [sid, s] : spaces_) {
    if (!s || s->profile_id() != profile_id || !s->browser() ||
        !s->browser()->GetWindow()) {
      continue;
    }
    if (s->ownership() == "agent" && IsRunningTask(*s)) {
      best_space = s.get();
      break;
    }
    if (!s->is_detached() && s->browser()->GetWindow()->IsVisible()) {
      best_space = s.get();
    } else if (!best_space) {
      best_space = s.get();
    }
  }
  if (best_space && best_space->browser() &&
      best_space->browser()->GetWindow()) {
    if (best_space->is_detached()) {
      best_space->browser()->GetWindow()->Show();
      best_space->browser()->GetWindow()->Activate();
    } else {
      SyncStageForProfile(profile_id, best_space->id(),
                          /*activate_active=*/true);
    }
    return;
  }
  if (GlobalBrowserCollection::GetInstance()) {
    BrowserWindowInterface* found = nullptr;
    GlobalBrowserCollection::GetInstance()->ForEach(
        [&](BrowserWindowInterface* browser) {
          if (browser &&
              browser->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
              ProfileIdForBrowserPtr(browser) == profile_id &&
              browser->GetWindow()) {
            found = browser;
            return false;
          }
          return true;
        },
        BrowserCollection::Order::kActivation);
    if (found && found->GetWindow()) {
      found->GetWindow()->Show();
      found->GetWindow()->Activate();
    }
  }
}

void SpaceService::LoadProfileByIdAsync(
    const std::string& profile_id,
    base::OnceCallback<void(Profile*)> callback) {
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    std::move(callback).Run(nullptr);
    return;
  }
  ProfileManager* manager = g_browser_process->profile_manager();
  if (profile_id.empty() || profile_id == "default") {
    std::move(callback).Run(ProfileManager::GetLastUsedProfile());
    return;
  }
  base::FilePath target_path;
  ProfileAttributesStorage& storage = manager->GetProfileAttributesStorage();
  for (ProfileAttributesEntry* entry :
       storage.GetAllProfilesAttributesSortedByNameWithCheck()) {
    if (entry && entry->GetPath().BaseName().AsUTF8Unsafe() == profile_id) {
      target_path = entry->GetPath();
      break;
    }
  }
  if (target_path.empty()) {
    target_path = manager->user_data_dir().AppendASCII(profile_id);
  }
  if (Profile* loaded = manager->GetProfileByPath(target_path)) {
    std::move(callback).Run(loaded);
    return;
  }
  manager->CreateProfileAsync(target_path, std::move(callback));
}

void SpaceService::CreateUserSpaceFrom(
    BrowserWindowInterface* from_browser,
    const std::optional<std::string>& profile_id) {
  const std::string fallback_pid =
      from_browser ? ProfileIdForBrowserPtr(from_browser) : "Default";
  gfx::Rect stage_bounds = StageBoundsForProfile(fallback_pid);
  Profile* fallback_profile = nullptr;
  if (from_browser) {
    Space* from_space = EnsureBrowserIsSpace(from_browser);
    fallback_profile = from_browser->GetProfile();
    if (ui::BaseWindow* fw = from_browser->GetWindow()) {
      const gfx::Rect fb = fw->GetBounds();
      if (!fb.IsEmpty() && (!from_space || !from_space->is_detached())) {
        stage_bounds = fb;
        SetStageBoundsForProfile(fallback_pid, fb);
      }
    }
  }
  base::WeakPtr<BrowserWindowInterface> from_weak =
      from_browser ? from_browser->GetWeakPtr()
                   : base::WeakPtr<BrowserWindowInterface>();
  if (profile_id.has_value() && !profile_id->empty()) {
    LoadProfileByIdAsync(
        *profile_id,
        base::BindOnce(&SpaceService::FinishCreateUserSpaceFrom,
                       weak_factory_.GetWeakPtr(), from_weak, stage_bounds));
    return;
  }
  if (!fallback_profile && g_browser_process &&
      g_browser_process->profile_manager()) {
    fallback_profile = ProfileManager::GetLastUsedProfile();
  }
  FinishCreateUserSpaceFrom(from_weak, stage_bounds, fallback_profile);
}

void SpaceService::PrepareNewUserSpace(
    BrowserWindowInterface* from_browser,
    const std::optional<std::string>& profile_id) {
  std::string stale_pid;
  if (prepared_new_space_id_ > 0) {
    if (Space* prev = FindSpace(prepared_new_space_id_)) {
      stale_pid = prev->profile_id();
    }
  }
  prepared_new_space_id_ = 0;
  commit_new_space_pending_ = false;
  if (!stale_pid.empty()) {
    SyncStageForProfile(stale_pid, /*preferred_space_id=*/0,
                        /*activate_active=*/false);
  }
  base::WeakPtr<BrowserWindowInterface> from_weak =
      from_browser ? from_browser->GetWeakPtr()
                   : base::WeakPtr<BrowserWindowInterface>();
  prepared_new_space_from_ = from_weak;

  const std::string fallback_pid =
      from_browser ? ProfileIdForBrowserPtr(from_browser) : "Default";
  gfx::Rect stage_bounds = StageBoundsForProfile(fallback_pid);
  Profile* fallback_profile = nullptr;
  if (from_browser) {
    Space* from_space = EnsureBrowserIsSpace(from_browser);
    fallback_profile = from_browser->GetProfile();
    if (ui::BaseWindow* fw = from_browser->GetWindow()) {
      const gfx::Rect fb = fw->GetBounds();
      if (!fb.IsEmpty() && (!from_space || !from_space->is_detached())) {
        stage_bounds = fb;
        SetStageBoundsForProfile(fallback_pid, fb);
      }
    }
  }
  if (profile_id.has_value() && !profile_id->empty()) {
    LoadProfileByIdAsync(
        *profile_id,
        base::BindOnce(&SpaceService::FinishPrepareNewUserSpace,
                       weak_factory_.GetWeakPtr(), from_weak, stage_bounds));
    return;
  }
  if (!fallback_profile && g_browser_process &&
      g_browser_process->profile_manager()) {
    fallback_profile = ProfileManager::GetLastUsedProfile();
  }
  FinishPrepareNewUserSpace(from_weak, stage_bounds, fallback_profile);
}

void SpaceService::FinishPrepareNewUserSpace(
    base::WeakPtr<BrowserWindowInterface> from_weak,
    gfx::Rect stage_bounds,
    Profile* profile) {
  BrowserWindowInterface* from_browser = from_weak.get();
  if (!profile) {
    return;
  }
  std::string name = "Space";
  if (IsNameInUse(name, std::nullopt)) {
    for (int n = 2; n < 10000; ++n) {
      name = "Space " + base::NumberToString(n);
      if (!IsNameInUse(name, std::nullopt)) {
        break;
      }
    }
  }
  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/true);
  create_params.should_trigger_session_restore = false;
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = ui::mojom::WindowShowState::kInactive;
  if (!stage_bounds.IsEmpty()) {
    create_params.initial_bounds = stage_bounds;
  }
  const std::string profile_basename =
      profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
  const int id = next_id_++;
  BrowserWindowInterface* browser =
      CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return;
  }
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("chrome://newtab/"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&blank);
  }
  RegisterSpace(id, std::move(name), /*created_by=*/"user",
                /*ownership=*/"user", profile_basename,
                ProfileDisplayName(profile), browser);
  const bool from_visible =
      from_browser && from_browser->GetWindow() &&
      from_browser->GetWindow()->IsVisible();
  if (from_visible && browser->GetWindow()) {
    ui::BaseWindow* nw = browser->GetWindow();
    if (!stage_bounds.IsEmpty() && !nw->IsFullscreen()) {
      nw->SetBounds(stage_bounds);
    }
    nw->ShowInactive();
#if BUILDFLAG(IS_MAC)
    OrderSpaceWindowBehind(nw->GetNativeWindow(),
                           from_browser->GetWindow()->GetNativeWindow(),
                           stage_bounds);
#endif
    prepared_new_space_id_ = id;
    if (commit_new_space_pending_) {
      CommitNewUserSpace(prepared_new_space_from_.get());
    }
    return;
  }
  prepared_new_space_id_ = 0;
  commit_new_space_pending_ = false;
  prepared_new_space_from_ = nullptr;
  SyncStageForProfile(profile_basename, id, /*activate_active=*/true);
}

void SpaceService::CommitNewUserSpace(BrowserWindowInterface* from_browser) {
  if (prepared_new_space_id_ <= 0) {
    commit_new_space_pending_ = true;
    prepared_new_space_from_ = from_browser
                                   ? from_browser->GetWeakPtr()
                                   : base::WeakPtr<BrowserWindowInterface>();
    return;
  }
  const int target_id = prepared_new_space_id_;
  prepared_new_space_id_ = 0;
  commit_new_space_pending_ = false;
  prepared_new_space_from_ = nullptr;
  SwitchToSpaceFrom(from_browser, target_id);
}

void SpaceService::DuplicateSpace(BrowserWindowInterface* host_browser,
                                  int space_id) {
  Space* source = FindSpace(space_id);
  if (!source) {
    return;
  }
  gfx::Rect stage_bounds = StageBoundsForProfile(source->profile_id());
  if (host_browser && host_browser->GetWindow()) {
    const gfx::Rect hb = host_browser->GetWindow()->GetBounds();
    if (!hb.IsEmpty()) {
      stage_bounds = hb;
      SetStageBoundsForProfile(source->profile_id(), hb);
    }
  }
  std::vector<GURL> urls;
  if (source->browser() && source->browser()->GetTabStripModel()) {
    TabStripModel* model = source->browser()->GetTabStripModel();
    for (int i = 0; i < model->count(); ++i) {
      if (content::WebContents* wc = model->GetWebContentsAt(i)) {
        const GURL u = wc->GetVisibleURL();
        if (u.is_valid()) {
          urls.push_back(u);
        }
      }
    }
  }
  if (urls.empty()) {
    urls.push_back(GURL("chrome://newtab/"));
  }
  const std::string source_thumb = source->cached_thumbnail();
  LoadProfileByIdAsync(
      source->profile_id(),
      base::BindOnce(
          [](base::WeakPtr<SpaceService> self, gfx::Rect bounds,
             std::vector<GURL> tab_urls, std::string inherited_thumb,
             Profile* profile) {
            if (!self || !profile) {
              return;
            }
            std::string name = "Space";
            if (self->IsNameInUse(name, std::nullopt)) {
              for (int n = 2; n < 10000; ++n) {
                name = "Space " + base::NumberToString(n);
                if (!self->IsNameInUse(name, std::nullopt)) {
                  break;
                }
              }
            }
            const std::string profile_basename =
                profile->GetOriginalProfile()
                    ->GetPath()
                    .BaseName()
                    .AsUTF8Unsafe();
            if (self->FindStageBrowserForProfile(profile_basename)) {
              const int id = self->next_id_++;
              Space* created = self->RegisterSpace(
                  id, std::move(name), /*created_by=*/"user",
                  /*ownership=*/"user", profile_basename,
                  ProfileDisplayName(profile), nullptr);
              if (created) {
                std::vector<ParkedTab> parked;
                for (const GURL& u : tab_urls) {
                  content::WebContents::CreateParams wcp(profile);
                  std::unique_ptr<content::WebContents> wc =
                      content::WebContents::Create(wcp);
                  if (wc) {
                    wc->GetController().LoadURL(
                        u, content::Referrer(),
                        ui::PAGE_TRANSITION_AUTO_TOPLEVEL, std::string());
                    wc->WasHidden();
                    ParkedTab pt;
                    pt.contents = std::move(wc);
                    parked.push_back(std::move(pt));
                  }
                }
                created->SetParkedTabs(std::move(parked), 0, {});
                if (!inherited_thumb.empty()) {
                  created->SetCachedThumbnail(inherited_thumb);
                }
                self->NotifySpacesChanged();
              }
              return;
            }
            BrowserWindowCreateParams create_params(profile,
                                                    /*from_user_gesture=*/true);
            create_params.should_trigger_session_restore = false;
            create_params.omit_from_session_restore = false;
            create_params.initial_show_state =
                ui::mojom::WindowShowState::kInactive;
            if (!bounds.IsEmpty()) {
              create_params.initial_bounds = bounds;
            }
            Space* created = nullptr;
            const std::string dup_pid =
                profile->GetOriginalProfile()
                    ->GetPath()
                    .BaseName()
                    .AsUTF8Unsafe();
            BrowserWindowInterface* browser =
                CreateBrowserWindow(std::move(create_params));
            if (!browser) {
              return;
            }
            for (size_t i = 0; i < tab_urls.size(); ++i) {
              NavigateParams nav(browser, tab_urls[i],
                                 ui::PAGE_TRANSITION_TYPED);
              nav.disposition = (i == 0 && browser->GetTabStripModel() &&
                                 browser->GetTabStripModel()->count() > 0)
                                    ? WindowOpenDisposition::kCurrentTab
                                    : WindowOpenDisposition::kNewBackgroundTab;
              Navigate(&nav);
            }
            const int id = self->next_id_++;
            created = self->RegisterSpace(
                id, std::move(name), /*created_by=*/"user",
                /*ownership=*/"user", dup_pid,
                ProfileDisplayName(profile), browser);
            self->SyncStageForProfile(dup_pid, /*preferred_space_id=*/0,
                                      /*activate_active=*/false);
            if (created && !inherited_thumb.empty()) {
              created->SetCachedThumbnail(inherited_thumb);
              self->NotifySpacesChanged();
            }
          },
          weak_factory_.GetWeakPtr(), stage_bounds, std::move(urls),
          source_thumb));
}

void SpaceService::FinishCreateUserSpaceFrom(
    base::WeakPtr<BrowserWindowInterface> from_weak,
    gfx::Rect stage_bounds,
    Profile* profile) {
  BrowserWindowInterface* from_browser = from_weak.get();
  if (!profile) {
    if (from_browser) {
      HideSpacesManager(from_browser);
    }
    return;
  }
  const std::string profile_basename =
      profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
  std::string name = "Space";
  if (IsNameInUse(name, std::nullopt)) {
    for (int n = 2; n < 10000; ++n) {
      name = "Space " + base::NumberToString(n);
      if (!IsNameInUse(name, std::nullopt)) {
        break;
      }
    }
  }
  if (BrowserWindowInterface* stage_browser =
          FindStageBrowserForProfile(profile_basename)) {
    Space* stage_space = FindSpaceByBrowser(stage_browser);
    const int id = next_id_++;
    Space* created =
        RegisterSpace(id, std::move(name), /*created_by=*/"user",
                      /*ownership=*/"user", profile_basename,
                      ProfileDisplayName(profile), nullptr);
    if (created && SwapStageSpace(stage_browser, stage_space, created,
                                  /*ensure_ntp_if_empty=*/true)) {
      if (from_browser && from_browser != stage_browser) {
        HideSpacesManager(from_browser, /*animate=*/false);
      }
      HideSpacesManager(stage_browser, /*animate=*/false);
      SyncStageForProfile(profile_basename, id, /*activate_active=*/true);
      NotifySpacesChanged();
      return;
    }
    spaces_.erase(id);
    EraseSpaceFromOrder(id);
  }
  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/true);
  create_params.should_trigger_session_restore = false;
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = ui::mojom::WindowShowState::kNormal;
  if (!stage_bounds.IsEmpty()) {
    create_params.initial_bounds = stage_bounds;
  }
  const int id = next_id_++;
  BrowserWindowInterface* browser =
      CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    if (from_browser) {
      HideSpacesManager(from_browser);
    }
    return;
  }
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("chrome://newtab/"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&blank);
  }
  RegisterSpace(id, std::move(name), /*created_by=*/"user",
                /*ownership=*/"user", profile_basename,
                ProfileDisplayName(profile), browser);
  if (from_browser && from_browser != browser) {
    HideSpacesManager(from_browser, /*animate=*/false);
  }
  SyncStageForProfile(profile_basename, id, /*activate_active=*/true);
}

void SpaceService::SwitchSpaceProfile(BrowserWindowInterface* host_browser,
                                      int space_id,
                                      const std::string& target_profile_id,
                                      bool reopen_overview) {
  Space* space = FindSpace(space_id);
  if (!space || target_profile_id.empty() ||
      space->profile_id() == target_profile_id) {
    return;
  }
  gfx::Rect stage_bounds = StageBoundsForProfile(target_profile_id);
  bool was_visible = false;
  if (host_browser && host_browser->GetWindow()) {
    const gfx::Rect hb = host_browser->GetWindow()->GetBounds();
    if (!hb.IsEmpty()) {
      stage_bounds = hb;
      SetStageBoundsForProfile(target_profile_id, hb);
    }
  }
  if (space->browser() && space->browser()->GetWindow()) {
    was_visible = space->browser()->GetWindow()->IsVisible();
    if (stage_bounds.IsEmpty()) {
      stage_bounds = space->browser()->GetWindow()->GetBounds();
    }
  }
  LoadProfileByIdAsync(
      target_profile_id,
      base::BindOnce(&SpaceService::FinishSwitchSpaceProfile,
                     weak_factory_.GetWeakPtr(), space_id, stage_bounds,
                     was_visible, reopen_overview));
}

void SpaceService::FinishSwitchSpaceProfile(int space_id,
                                            gfx::Rect stage_bounds,
                                            bool was_visible,
                                            bool reopen_overview,
                                            Profile* target_profile) {
  Space* space = FindSpace(space_id);
  if (!space || !target_profile) {
    return;
  }
  BrowserWindowInterface* old_browser = space->browser();
  std::vector<GURL> urls;
  int active_idx = 0;
  if (old_browser && old_browser->GetTabStripModel()) {
    TabStripModel* model = old_browser->GetTabStripModel();
    active_idx = std::max(0, model->active_index());
    for (int i = 0; i < model->count(); ++i) {
      if (content::WebContents* wc = model->GetWebContentsAt(i)) {
        const GURL u = wc->GetVisibleURL();
        if (u.is_valid()) {
          urls.push_back(u);
        }
      }
    }
  }
  if (urls.empty()) {
    urls.push_back(GURL("chrome://newtab/"));
  }

  BrowserWindowCreateParams create_params(target_profile,
                                          /*from_user_gesture=*/true);
  create_params.should_trigger_session_restore = false;
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state =
      was_visible ? ui::mojom::WindowShowState::kNormal
                  : ui::mojom::WindowShowState::kInactive;
  if (!stage_bounds.IsEmpty()) {
    create_params.initial_bounds = stage_bounds;
  }
  const std::string profile_basename =
      target_profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
  BrowserWindowInterface* new_browser =
      CreateBrowserWindow(std::move(create_params));
  if (!new_browser) {
    return;
  }
  for (size_t i = 0; i < urls.size(); ++i) {
    NavigateParams nav(new_browser, urls[i], ui::PAGE_TRANSITION_TYPED);
    nav.disposition = (i == 0 && new_browser->GetTabStripModel() &&
                       new_browser->GetTabStripModel()->count() > 0)
                          ? WindowOpenDisposition::kCurrentTab
                          : WindowOpenDisposition::kNewBackgroundTab;
    Navigate(&nav);
  }
  if (TabStripModel* new_model = new_browser->GetTabStripModel();
      new_model && active_idx < new_model->count()) {
    new_model->ActivateTabAt(active_idx);
  }

  space->SetProfile(profile_basename, ProfileDisplayName(target_profile));
  space->AttachBrowser(new_browser);
  AssignPrivateDownloadDirectory(*space, target_profile->GetPath());
  PersistSpace(*space);
  RequestAttachSpaceOverlay(new_browser);

  if (ui::BaseWindow* nw = new_browser->GetWindow();
      nw && !stage_bounds.IsEmpty() && !nw->IsFullscreen()) {
    nw->SetBounds(stage_bounds);
  }
  if (old_browser && old_browser != new_browser && old_browser->GetWindow()) {
    if (UnloadController* unload = UnloadController::From(old_browser)) {
      unload->set_force_skip_warning_user_on_close(true);
    }
    old_browser->GetWindow()->Close();
  }
  if (was_visible) {
    SyncStageForProfile(profile_basename, space_id, /*activate_active=*/true);
  } else {
    SyncStageForProfile(profile_basename, /*preferred_space_id=*/0,
                        /*activate_active=*/false);
  }
  NotifySpacesChanged();
  if (was_visible && reopen_overview) {
    if (SpaceOverlayView* overlay = FindOverlayForBrowser(new_browser)) {
      overlay->ShowSpacesManager();
      NotifySpacesChanged();
    }
  }
}

void SpaceService::CreateAccountAndApply(BrowserWindowInterface* host_browser,
                                         std::optional<int> target_space_id,
                                         const std::string& account_name,
                                         bool reopen_overview) {
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    return;
  }
  const std::string trimmed = account_name.empty() ? "Account" : account_name;
  const std::string host_pid =
      host_browser ? ProfileIdForBrowserPtr(host_browser) : "Default";
  gfx::Rect stage_bounds = StageBoundsForProfile(host_pid);
  if (host_browser && host_browser->GetWindow()) {
    const gfx::Rect hb = host_browser->GetWindow()->GetBounds();
    if (!hb.IsEmpty()) {
      stage_bounds = hb;
      SetStageBoundsForProfile(host_pid, hb);
    }
  }
  base::WeakPtr<BrowserWindowInterface> host_weak =
      host_browser ? host_browser->GetWeakPtr()
                   : base::WeakPtr<BrowserWindowInterface>();
  ProfileManager::CreateMultiProfileAsync(
      base::UTF8ToUTF16(trimmed),
      /*icon_index=*/profiles::GetPlaceholderAvatarIndex(),
      /*is_hidden=*/false,
      base::BindOnce(
          [](base::WeakPtr<SpaceService> self,
             base::WeakPtr<BrowserWindowInterface> host_weak,
             std::optional<int> target_space_id, gfx::Rect stage_bounds,
             bool reopen_overview, Profile* new_profile) {
            if (!self || !new_profile) {
              return;
            }
            BrowserWindowInterface* host_browser = host_weak.get();
            const std::string new_id =
                new_profile->GetOriginalProfile()
                    ->GetPath()
                    .BaseName()
                    .AsUTF8Unsafe();
            if (target_space_id.has_value() && *target_space_id > 0) {
              self->SwitchSpaceProfile(host_browser, *target_space_id, new_id,
                                       reopen_overview);
            } else {
              self->FinishCreateUserSpaceFrom(host_weak, stage_bounds,
                                              new_profile);
            }
            self->NotifySpacesChanged();
          },
          weak_factory_.GetWeakPtr(), host_weak, target_space_id, stage_bounds,
          reopen_overview));
}

SpaceOverlayView* SpaceService::FindOverlayForBrowser(
    BrowserWindowInterface* browser) const {
  if (!browser) {
    return nullptr;
  }
  auto it = browser_overlays_.find(browser);
  return it == browser_overlays_.end() ? nullptr : it->second.get();
}

void SpaceService::OnOverlayDestroyed(SpaceOverlayView* overlay) {
  if (!overlay) {
    return;
  }
  for (auto it = browser_overlays_.begin(); it != browser_overlays_.end();) {
    if (it->second.get() == overlay) {
      if (Space* space = FindSpaceByBrowser(it->first.get());
          space && space->overlay() == overlay) {
        space->SetOverlay(nullptr);
      }
      it = browser_overlays_.erase(it);
    } else {
      ++it;
    }
  }
}

void SpaceService::ShowSpacesManager(BrowserWindowInterface* browser) {
  if (!IsSpaceEligibleBrowser(browser)) {
    return;
  }
  Space* space = EnsureBrowserIsSpace(browser);
  AdoptOpenBrowsersForProfile(ProfileIdForBrowserPtr(browser));
  SpaceOverlayView* overlay = FindOverlayForBrowser(browser);
  if (!overlay) {
    return;
  }
  if (overlay->spaces_manager_visible()) {
    return;
  }
  if (ui::BaseWindow* w = browser->GetWindow()) {
    const gfx::Rect b = w->GetBounds();
    if (!b.IsEmpty() && (!space || !space->is_detached())) {
      SetStageBoundsForProfile(ProfileIdForBrowserPtr(browser), b);
    }
  }
  base::WeakPtr<BrowserWindowInterface> browser_weak = browser->GetWeakPtr();
  const uint64_t gen = ++overview_show_gen_;
  // Grab a crisp full-window snapshot (tabstrip + toolbar + webpage) BEFORE
  // placing the Spaces overlay over the window so the active card & zoom
  // animation show the real browser frame.
  auto reveal = base::BindOnce(
      [](base::WeakPtr<SpaceService> self,
         base::WeakPtr<BrowserWindowInterface> bw, uint64_t expected_gen,
         const std::string&) {
        BrowserWindowInterface* b = bw.get();
        if (!self || !b || self->overview_show_gen_ != expected_gen) {
          return;
        }
        ++self->overview_show_gen_;
        if (SpaceOverlayView* ov = self->FindOverlayForBrowser(b)) {
          if (!ov->spaces_manager_visible()) {
            ov->ShowSpacesManager();
            self->NotifySpacesChanged();
          }
        }
      },
      weak_factory_.GetWeakPtr(), browser_weak, gen);

  if (space) {
    CaptureWindowThumbnail(space->id(), browser, std::move(reveal));
    // Safety net: never delay overview more than 120ms if snapshot is slow.
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<SpaceService> self,
               base::WeakPtr<BrowserWindowInterface> bw,
               uint64_t expected_gen) {
              BrowserWindowInterface* b = bw.get();
              if (!self || !b || self->overview_show_gen_ != expected_gen) {
                return;
              }
              ++self->overview_show_gen_;
              if (SpaceOverlayView* ov = self->FindOverlayForBrowser(b)) {
                if (!ov->spaces_manager_visible()) {
                  ov->ShowSpacesManager();
                  self->NotifySpacesChanged();
                }
              }
            },
            weak_factory_.GetWeakPtr(), browser_weak, gen),
        base::Milliseconds(120));
  } else {
    overlay->ShowSpacesManager();
    NotifySpacesChanged();
  }
}

void SpaceService::HideSpacesManager(BrowserWindowInterface* browser,
                                     bool animate) {
  ++overview_show_gen_;
  if (SpaceOverlayView* overlay = FindOverlayForBrowser(browser)) {
    overlay->HideSpacesManager(animate);
    NotifySpacesChanged();
  }
}

void SpaceService::ToggleSpacesManager(BrowserWindowInterface* browser) {
  if (SpaceOverlayView* overlay = FindOverlayForBrowser(browser)) {
    if (overlay->spaces_manager_visible()) {
      HideSpacesManager(browser, /*animate=*/true);
    } else {
      // Route through ShowSpacesManager() so clicking the top-right global
      // button always captures a fresh 1280px Viz snapshot before opening.
      ShowSpacesManager(browser);
    }
  }
}

bool SpaceService::IsSpacesManagerOpen(BrowserWindowInterface* browser) const {
  SpaceOverlayView* overlay = FindOverlayForBrowser(browser);
  return overlay && overlay->spaces_manager_visible();
}

void SpaceService::DispatchOverviewCommand(BrowserWindowInterface* browser,
                                           const std::string& command,
                                           int arg) {
  if (SpaceOverlayView* overlay = FindOverlayForBrowser(browser)) {
    overlay->DispatchOverviewCommand(command, arg);
  }
}

base::CallbackListSubscription SpaceService::RegisterSpacesChangedCallback(
    base::RepeatingClosure callback) {
  return spaces_changed_callbacks_.Add(std::move(callback));
}

void SpaceService::NotifySpacesChanged() {
  if (swapping_stage_) {
    return;
  }
  spaces_changed_callbacks_.Notify();
}

void SpaceService::RefreshAllOverlays() {
  for (const auto& [id, space] : spaces_) {
    if (space && space->overlay()) {
      space->overlay()->RefreshFromSpace(*space);
    }
  }
  NotifySpacesChanged();
}

void SpaceService::CaptureThumbnail(
    int space_id,
    gfx::Size size,
    base::OnceCallback<void(const SkBitmap&)> callback) {
  Space* space = FindSpace(space_id);
  if (!space) {
    // Space was deleted or never existed; answer with an empty bitmap rather
    // than dropping the callback.
    std::move(callback).Run(SkBitmap());
    return;
  }
  space->CaptureThumbnail(size, std::move(callback));
}

bool SpaceService::ConfirmSpaceWindowClose(BrowserWindowInterface* browser) {
  if (browser_shutdown::HasShutdownStarted() ||
      browser_shutdown::IsTryingToQuit() ||
      (g_browser_process && g_browser_process->IsShuttingDown())) {
    return true;
  }
  Space* space = FindSpaceByBrowser(browser);
  if (!space) {
    return true;
  }
  if (space->close_confirmed()) {
    return true;
  }
  if (!space->is_pinned() && !IsRunningTask(*space) &&
      !space->IsAssignedToAgent()) {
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
  const std::string closed_profile_id = space->profile_id();
  const bool was_detached = space->is_detached();
  auto active_it = active_stage_space_id_by_profile_.find(closed_profile_id);
  if (active_it != active_stage_space_id_by_profile_.end() &&
      active_it->second == id) {
    active_stage_space_id_by_profile_.erase(active_it);
  }
  if (!space->pending_removal()) {
    if (temporary_control_leases_.contains(id)) {
      ReleaseTemporaryControlLease(id, /*clear_stop_guard=*/true);
    }
    if (!space->has_live_tabs() &&
        (space->task_status() == TaskStatus::kRunning ||
         space->task_status() == TaskStatus::kNeedAction)) {
      space->SetTaskStatus(TaskStatus::kNone);
    }
    // Closing the window keeps the Space so Space Manager can reopen it.
    RememberClosedSpace(*space);
  } else {
    DeletePrivateDownloadDirectory(*space);
    RemoveClosedRecord(*space);
    temporary_control_leases_.erase(id);
    spaces_.erase(id);
    EraseSpaceFromOrder(id);
  }
  const bool shutting_down =
      browser_shutdown::HasShutdownStarted() ||
      browser_shutdown::IsTryingToQuit() ||
      (g_browser_process && g_browser_process->IsShuttingDown());
  // Ensure parked WebContents never outlive their Profile/stage window teardown.
  if (shutting_down ||
      (!was_detached && !FindStageBrowserForProfile(closed_profile_id))) {
    for (const auto& [sid, s] : spaces_) {
      if (s && s->profile_id() == closed_profile_id && s->has_parked_tabs()) {
        if (s->task_status() == TaskStatus::kRunning ||
            s->task_status() == TaskStatus::kNeedAction) {
          s->SetTaskStatus(TaskStatus::kNone);
        }
        RememberClosedSpace(*s);
        s->ClearParkedTabs();
      }
    }
  }
  SyncStageForProfile(closed_profile_id, /*preferred_space_id=*/0,
                      /*activate_active=*/true);
  NotifySpacesChanged();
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
  const auto lease_it = temporary_control_leases_.find(space.id());
  const std::string& persisted_ownership =
      lease_it != temporary_control_leases_.end()
          ? lease_it->second->prev_ownership
          : space.ownership();
  const bool persisted_user_in_control =
      lease_it != temporary_control_leases_.end() ? false
                                                  : space.user_in_control();
  const std::string persisted_reason =
      lease_it != temporary_control_leases_.end()
          ? std::string()
          : space.user_in_control_reason();
  const TaskStatus persisted_status =
      lease_it != temporary_control_leases_.end()
          ? lease_it->second->prev_task_status
          : space.task_status();
  using space_session::kSpaceCreatedByKey;
  using space_session::kSpaceIdKey;
  using space_session::kSpaceNameKey;
  using space_session::kSpaceOwnershipKey;
  session->AddWindowExtraData(window_id, kSpaceIdKey,
                              base::NumberToString(space.id()));
  session->AddWindowExtraData(window_id, kSpaceNameKey, space.name());
  session->AddWindowExtraData(window_id, kSpaceCreatedByKey, space.created_by());
  session->AddWindowExtraData(window_id, kSpaceOwnershipKey,
                              persisted_ownership);
  session->AddWindowExtraData(window_id, space_session::kSpaceUserInControlKey,
                              persisted_user_in_control ? "1" : "0");
  session->AddWindowExtraData(
      window_id, space_session::kSpaceUserInControlReasonKey, persisted_reason);
  session->AddWindowExtraData(
      window_id, space_session::kSpaceTaskStatusKey,
      base::NumberToString(static_cast<int>(persisted_status)));
  session->AddWindowExtraData(window_id, space_session::kSpacePinnedKey,
                              space.is_pinned() ? "1" : "0");
  session->AddWindowExtraData(window_id, space_session::kSpaceDetachedKey,
                              space.is_detached() ? "1" : "0");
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
  AppendSpaceToOrder(id);
  PersistSpace(*raw);
  if (browser && browser->GetProfile()) {
    AssignPrivateDownloadDirectory(*raw, browser->GetProfile()->GetPath());
  }
  // BrowserView registers the attach hook; no-op until InitViews / hook set.
  RequestAttachSpaceOverlay(browser);
  NotifySpacesChanged();
  return raw;
}

void SpaceService::AdoptRestoredBrowser(
    BrowserWindowInterface* browser,
    const std::map<std::string, std::string>& extra_data) {
  if (!IsSpaceEligibleBrowser(browser)) {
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
  Profile* profile = browser->GetProfile();
  const std::string profile_basename =
      profile ? profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe()
              : std::string();
  if (Space* existing = FindSpace(space_id)) {
    if (existing->profile_id() == profile_basename && !existing->browser()) {
      existing->AttachBrowser(browser);
      auto detach_it = extra_data.find(space_session::kSpaceDetachedKey);
      if (detach_it != extra_data.end() && detach_it->second == "1") {
        existing->SetDetached(true);
      }
      RemoveClosedRecord(*existing);
      PersistSpace(*existing);
      return;
    }
    space_id = next_id_++;
  }
  if (FindSpaceByBrowser(browser)) {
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
  auto pin_it = extra_data.find(space_session::kSpacePinnedKey);
  if (pin_it != extra_data.end() && pin_it->second == "1") {
    raw->SetPinned(true);
  }
  auto detach_it = extra_data.find(space_session::kSpaceDetachedKey);
  if (detach_it != extra_data.end() && detach_it->second == "1") {
    raw->SetDetached(true);
  }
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
                        base::WeakPtr<BrowserWindowInterface> weak_browser) {
                       BrowserWindowInterface* browser = weak_browser.get();
                       if (!self || !browser) {
                         return;
                       }
                       RequestAttachSpaceOverlay(browser);
                     },
                     weak_factory_.GetWeakPtr(), browser->GetWeakPtr()));
}

void SpaceService::MaybeAttachOverlayViews(BrowserWindowInterface* browser,
                                           views::View* contents_parent) {
  if (!IsSpaceEligibleBrowser(browser) || !contents_parent) {
    return;
  }
  if (Profile* profile = browser->GetProfile()) {
    BrowseokayAccountService::GetInstance()->MaybeStartSessionForProfile(
        profile->GetOriginalProfile());
  }
  Space* space = FindSpaceByBrowser(browser);
  SpaceOverlayView* overlay = FindOverlayForBrowser(browser);
  if (!overlay) {
    auto created = std::make_unique<SpaceOverlayView>(
        space ? space->id() : 0, browser);
    overlay = contents_parent->AddChildView(std::move(created));
    // Fill the contents parent so Layout can place the control bar / Spaces WebUI.
    overlay->SetBoundsRect(contents_parent->GetLocalBounds());
    browser_overlays_[browser] = overlay;
  }
  if (space) {
    overlay->SetSpaceId(space->id());
    if (space->overlay() != overlay) {
      space->SetOverlay(overlay);
    } else {
      overlay->RefreshFromSpace(*space);
    }
  }
}

void SpaceService::HandleOverlayTakeOverPressed(int space_id) {
  Space* space = FindSpace(space_id);
  if (!space || !space->IsAssignedToAgent()) {
    // Done / Failed / plain user windows are resumed with claimTaskSpace,
    // not by the overlay Take over button.
    return;
  }
  auto lease_it = temporary_control_leases_.find(space_id);
  if (space->user_in_control()) {
    // "Return to agent" hands the same task back. Ownership stays agent.
    space->SetUserInControl(false);
    if (lease_it != temporary_control_leases_.end() && lease_it->second) {
      lease_it->second->release_timer.Start(
          FROM_HERE, lease_it->second->ttl,
          base::BindOnce(&SpaceService::ReleaseTemporaryControlLease,
                         weak_factory_.GetWeakPtr(), space_id,
                         /*clear_stop_guard=*/true));
    }
  } else {
    // "Take over" is the user taking the running task.
    space->SetUserInControl(true, "manual_takeover");
    if (lease_it != temporary_control_leases_.end() && lease_it->second) {
      lease_it->second->release_timer.Stop();
    }
  }
  OnSpaceControlChanged(*space);
}

void SpaceService::HandleOverlayStopPressed(int space_id) {
  Space* space = FindSpace(space_id);
  if (!space) {
    return;
  }
  auto lease_it = temporary_control_leases_.find(space_id);
  if (lease_it != temporary_control_leases_.end() && lease_it->second) {
    ReleaseTemporaryControlLease(space_id, /*clear_stop_guard=*/false);
    lease_it->second->user_stopped = true;
    lease_it->second->release_timer.Start(
        FROM_HERE, base::Milliseconds(3000),
        base::BindOnce(&SpaceService::ReleaseTemporaryControlLease,
                       weak_factory_.GetWeakPtr(), space_id,
                       /*clear_stop_guard=*/true));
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
  NotifySpacesChanged();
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
  EnsureClosedSpacesLoaded();
  base::ListValue list;
  for (const auto& [id, space] : spaces_) {
    if (!space) {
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

  const std::string profile_basename =
      profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
  gfx::Rect stage_bounds = StageBoundsForProfile(profile_basename);
  if (stage_bounds.IsEmpty()) {
    if (BrowserWindowInterface* stage_browser =
            FindStageBrowserForProfile(profile_basename);
        stage_browser && stage_browser->GetWindow()) {
      stage_bounds = stage_browser->GetWindow()->GetBounds();
      if (!stage_bounds.IsEmpty()) {
        SetStageBoundsForProfile(profile_basename, stage_bounds);
      }
    }
  }
  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/false);
  create_params.should_trigger_session_restore = false;
  // Tracked by SessionService so Space id survives restart (design §5.4).
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = ui::mojom::WindowShowState::kInactive;
  if (!stage_bounds.IsEmpty()) {
    create_params.initial_bounds = stage_bounds;
  }

  BrowserWindowInterface* browser =
      CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return ErrorResult("No active browser", ego_errors::kBrowserUnavailable);
  }
  // Faithful: ego task spaces start with one blank tab, silently in background.
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("about:blank"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::kNewForegroundTab;
    blank.window_action = NavigateParams::WindowAction::kNoAction;
    Navigate(&blank);
  }

  const int id = next_id_++;
  Space* raw =
      RegisterSpace(id, name, /*created_by=*/"agent", /*ownership=*/"agent",
                    profile_basename, ProfileDisplayName(profile), browser);
  SyncStageForProfile(profile_basename, /*preferred_space_id=*/0,
                      /*activate_active=*/false);
  if (raw) {
    raw->UpdateAgentKeepAlive();
  }
  return SuccessTask(*raw);
}

BrowserWindowInterface* SpaceService::CreateUserSpace(
    Profile* profile,
    const std::optional<std::string>& profile_id) {
  if (profile_id.has_value() && !profile_id->empty()) {
    base::Value err;
    if (Profile* resolved = ResolveProfile(profile_id, &err)) {
      profile = resolved;
    }
  }
  if (!profile) {
    profile = g_browser_process->profile_manager()->GetLastUsedProfile();
  }
  if (!profile) {
    return nullptr;
  }
  profile = profile->GetOriginalProfile();
  std::string name;
  for (int n = 1; n < 10000; ++n) {
    name = "Space " + base::NumberToString(n);
    if (!IsNameInUse(name, std::nullopt)) {
      break;
    }
  }
  const std::string profile_basename =
      profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
  if (BrowserWindowInterface* stage_browser =
          FindStageBrowserForProfile(profile_basename)) {
    Space* stage_space = FindSpaceByBrowser(stage_browser);
    const int id = next_id_++;
    Space* created =
        RegisterSpace(id, name, /*created_by=*/"user", /*ownership=*/"user",
                      profile_basename, ProfileDisplayName(profile), nullptr);
    if (created && SwapStageSpace(stage_browser, stage_space, created,
                                  /*ensure_ntp_if_empty=*/true)) {
      SyncStageForProfile(profile_basename, id, /*activate_active=*/true);
      NotifySpacesChanged();
      return stage_browser;
    }
    spaces_.erase(id);
    EraseSpaceFromOrder(id);
  }
  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/true);
  create_params.should_trigger_session_restore = false;
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = ui::mojom::WindowShowState::kNormal;
  BrowserWindowInterface* browser =
      CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return nullptr;
  }
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("about:blank"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&blank);
  }
  const int id = next_id_++;
  RegisterSpace(id, name, /*created_by=*/"user", /*ownership=*/"user",
                profile_basename, ProfileDisplayName(profile), browser);
  SyncStageForProfile(profile_basename, id, /*activate_active=*/true);
  return browser;
}

void SpaceService::CreateUserSpaceWithTabs(
    BrowserWindowInterface* source_browser,
    const std::vector<int>& indices) {
  if (!source_browser || !source_browser->GetTabStripModel() ||
      indices.empty()) {
    return;
  }
  TabStripModel* source = source_browser->GetTabStripModel();
  std::vector<GURL> urls;
  for (int index : indices) {
    if (index >= 0 && index < source->count()) {
      if (content::WebContents* wc = source->GetWebContentsAt(index)) {
        const GURL url = wc->GetVisibleURL();
        if (url.is_valid()) {
          urls.push_back(url);
        }
      }
    }
  }
  if (urls.empty()) {
    return;
  }
  BrowserWindowInterface* dest = CreateUserSpace(source_browser->GetProfile());
  if (!dest || !dest->GetTabStripModel()) {
    return;
  }
  TabStripModel* dest_model = dest->GetTabStripModel();
  // Replace initial about:blank with the first moved tab, append the rest.
  for (size_t i = 0; i < urls.size(); ++i) {
    NavigateParams nav(dest, urls[i], ui::PAGE_TRANSITION_LINK);
    nav.disposition = (i == 0 && dest_model->count() == 1)
                          ? WindowOpenDisposition::kCurrentTab
                          : WindowOpenDisposition::kNewForegroundTab;
    Navigate(&nav);
  }
  // Close moved tabs in source window (keep at least one tab if all were selected).
  if (static_cast<int>(indices.size()) < source->count()) {
    std::vector<int> sorted = indices;
    std::sort(sorted.rbegin(), sorted.rend());
    for (int idx : sorted) {
      if (idx >= 0 && idx < source->count() && source->count() > 1) {
        source->CloseWebContentsAt(idx, TabCloseTypes::CLOSE_NONE);
      }
    }
  } else {
    while (source->count() > 1) {
      source->CloseWebContentsAt(source->count() - 1, TabCloseTypes::CLOSE_NONE);
    }
    if (source->count() == 1) {
      NavigateParams nav(source_browser, GURL("chrome://newtab/"),
                         ui::PAGE_TRANSITION_LINK);
      nav.disposition = WindowOpenDisposition::kCurrentTab;
      nav.window_action = NavigateParams::WindowAction::kNoAction;
      Navigate(&nav);
    }
  }
}

void SpaceService::ContainSpaceNavigation(NavigateParams* params) {
  if (!params) {
    return;
  }
  if (params->disposition != WindowOpenDisposition::kNewWindow &&
      params->disposition != WindowOpenDisposition::kNewPopup) {
    return;
  }
  BrowserWindowInterface* browser = params->browser.get();
  if (!browser && params->source_contents) {
    browser = GlobalBrowserCollection::GetInstance()->FindBrowserWithTab(
        params->source_contents);
  }
  Space* space = browser ? FindSpaceByBrowser(browser) : nullptr;
  if (!space || !space->browser() || !space->IsAssignedToAgent()) {
    return;
  }
  const bool background = space->ownership() == "agent" &&
                          !space->user_in_control();
  params->browser = space->browser();
  params->disposition = background ? WindowOpenDisposition::kNewBackgroundTab
                                   : WindowOpenDisposition::kNewForegroundTab;
  if (background) {
    params->window_action = NavigateParams::WindowAction::kNoAction;
  }
}

base::Value SpaceService::ClaimTaskSpace(
    int id,
    const std::optional<std::string>& name) {
  EnsureClosedSpacesLoaded();
  Space* space = FindSpace(id);
  if (!space) {
    return ErrorResult(EgoTaskSpaceNotFoundMessage(id),
                       ego_errors::kTaskSpaceNotFound);
  }
  if (!space->browser() && !EnsureSpaceWindow(space, /*activate=*/false)) {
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
  // Agent-initiated close never asks for confirmation: only a user-driven
  // window close goes through ConfirmSpaceWindowClose (design §5.4). Without
  // this, the close confirmation dialog blocks the helper RPC for 30s.
  space->SetPendingRemoval();
  space->SetCloseConfirmed();
  if (space->browser()) {
    if (!space->is_detached() && space->browser()->GetWindow() &&
        space->browser()->GetWindow()->IsVisible()) {
      Space* fallback = nullptr;
      for (int sid : OrderedVisibleSpaceIdsForProfile(space->profile_id())) {
        if (Space* cand = FindSpace(sid);
            cand && sid != id && !cand->is_detached() && !cand->browser() &&
            cand->has_parked_tabs()) {
          fallback = cand;
          break;
        }
      }
      if (!fallback) {
        for (const auto& [sid, s] : spaces_) {
          if (s && sid != id && s->profile_id() == space->profile_id() &&
              !s->is_detached() && !s->browser() &&
              (s->has_parked_tabs() || s->ownership() == "user")) {
            fallback = s.get();
            break;
          }
        }
      }
      if (!fallback) {
        if (space->browser()->GetProfile()) {
          std::string fallback_name = "Space";
          if (IsNameInUse(fallback_name, std::nullopt)) {
            for (int n = 2; n < 10000; ++n) {
              fallback_name = "Space " + base::NumberToString(n);
              if (!IsNameInUse(fallback_name, std::nullopt)) {
                break;
              }
            }
          }
          const int fallback_id = next_id_++;
          fallback = RegisterSpace(
              fallback_id, std::move(fallback_name), /*created_by=*/"user",
              /*ownership=*/"user", space->profile_id(), space->profile_name(),
              nullptr);
        }
      }
      if (fallback &&
          SwapStageSpace(space->browser(), space, fallback,
                         /*ensure_ntp_if_empty=*/true)) {
        space->ClearParkedTabs();
        DeletePrivateDownloadDirectory(*space);
        RemoveClosedRecord(*space);
        temporary_control_leases_.erase(id);
        spaces_.erase(id);
        EraseSpaceFromOrder(id);
        SyncStageForProfile(fallback->profile_id(), fallback->id(),
                            /*activate_active=*/false);
        NotifySpacesChanged();
        return base::Value(msg);
      }
    }
    if (UnloadController* unload = UnloadController::From(space->browser())) {
      unload->set_force_skip_warning_user_on_close(true);
    }
    if (ui::BaseWindow* window = space->browser()->GetWindow()) {
      window->Close();
    }
    return base::Value(msg);
  }
  DeletePrivateDownloadDirectory(*space);
  RemoveClosedRecord(*space);
  temporary_control_leases_.erase(id);
  spaces_.erase(id);
  EraseSpaceFromOrder(id);
  NotifySpacesChanged();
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
  NotifySpacesChanged();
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
  if (!selected_space_id.has_value()) {
    for (const auto& [sid, lease] : temporary_control_leases_) {
      if (!lease || lease->user_stopped) {
        continue;
      }
      if (Space* leased_space = FindSpace(sid)) {
        if (leased_space->user_in_control()) {
          return ErrorResult(
              EgoControlErrorMessage(leased_space->user_in_control_reason()),
              ego_errors::kTaskSpaceUserInControl);
        }
        leased_space->SetAgentTaskState(state);
        lease->release_timer.Start(
            FROM_HERE, lease->ttl,
            base::BindOnce(&SpaceService::ReleaseTemporaryControlLease,
                           weak_factory_.GetWeakPtr(), sid,
                           /*clear_stop_guard=*/true));
        NotifySpacesChanged();
        return base::Value(base::NumberToString(leased_space->id()) +
                           " state updated.");
      }
    }
  }
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  space->SetAgentTaskState(state);
  NotifySpacesChanged();
  return base::Value(base::NumberToString(space->id()) + " state updated.");
}

Space* SpaceService::ResolveWorkspaceControlSpace(
    std::optional<int> preferred_space_id,
    const std::optional<std::string>& profile_id) {
  if (preferred_space_id.has_value()) {
    if (Space* s = FindSpace(*preferred_space_id); s && s->browser()) {
      return s;
    }
  }
  std::string target_profile;
  if (profile_id.has_value() && !profile_id->empty()) {
    target_profile = *profile_id;
  } else if (g_browser_process && g_browser_process->profile_manager()) {
    target_profile = g_browser_process->profile_manager()
                         ->GetLastUsedProfileDir()
                         .BaseName()
                         .AsUTF8Unsafe();
  }

  for (const auto& [sid, lease] : temporary_control_leases_) {
    if (!lease || lease->user_stopped) {
      continue;
    }
    if (Space* s = FindSpace(sid);
        s && s->browser() &&
        (target_profile.empty() || s->profile_id() == target_profile)) {
      return s;
    }
  }

  for (const auto& [id, space] : spaces_) {
    if (!space || !space->browser() || !space->browser()->GetWindow()) {
      continue;
    }
    if (!target_profile.empty() && space->profile_id() != target_profile) {
      continue;
    }
    if (space->browser()->GetWindow()->IsVisible()) {
      return space.get();
    }
  }

  if (GlobalBrowserCollection::GetInstance()) {
    BrowserWindowInterface* target_browser = nullptr;
    GlobalBrowserCollection::GetInstance()->ForEach(
        [&](BrowserWindowInterface* browser) {
          if (!IsSpaceEligibleBrowser(browser) || !browser->GetWindow()) {
            return true;
          }
          if (!target_profile.empty() &&
              ProfileIdForBrowserPtr(browser) != target_profile) {
            return true;
          }
          target_browser = browser;
          return false;
        },
        BrowserCollection::Order::kActivation);
    if (!target_browser && !target_profile.empty()) {
      GlobalBrowserCollection::GetInstance()->ForEach(
          [&](BrowserWindowInterface* browser) {
            if (!IsSpaceEligibleBrowser(browser) || !browser->GetWindow()) {
              return true;
            }
            target_browser = browser;
            return false;
          },
          BrowserCollection::Order::kActivation);
    }
    if (target_browser) {
      if (Space* existing = FindSpaceByBrowser(target_browser)) {
        return existing;
      }
      return EnsureBrowserIsSpace(target_browser);
    }
  }

  for (const auto& [id, space] : spaces_) {
    if (space && space->browser()) {
      if (target_profile.empty() || space->profile_id() == target_profile) {
        return space.get();
      }
    }
  }
  return nullptr;
}

void SpaceService::ReleaseTemporaryControlLease(int space_id,
                                                bool clear_stop_guard) {
  auto it = temporary_control_leases_.find(space_id);
  if (it == temporary_control_leases_.end()) {
    return;
  }
  std::unique_ptr<TemporaryControlLease>& lease = it->second;
  const bool already_stopped = lease && lease->user_stopped;
  const std::string prev_ownership =
      lease ? lease->prev_ownership : std::string("user");
  const TaskStatus prev_status =
      lease ? lease->prev_task_status : TaskStatus::kNone;
  if (lease) {
    lease->release_timer.Stop();
  }
  if (clear_stop_guard) {
    temporary_control_leases_.erase(it);
  }
  if (!already_stopped) {
    if (Space* space = FindSpace(space_id)) {
      space->SetTemporaryAgentTitle({});
      space->SetAgentTaskState({});
      space->SetOwnership(prev_ownership);
      space->SetTaskStatus(prev_status);
      space->SetUserInControl(false);
      PersistSpace(*space);
    }
    NotifySpacesChanged();
  }
}

base::Value SpaceService::BeginAgentControl(
    std::optional<int> selected_space_id,
    const base::DictValue& options) {
  std::optional<int> opt_space_id = options.FindInt("spaceId");
  std::optional<std::string> profile_id;
  if (const std::string* p = options.FindString("profileId"); p && !p->empty()) {
    profile_id = *p;
  }
  const std::string* raw_title = options.FindString("title");
  const std::string title =
      (raw_title && !raw_title->empty()) ? *raw_title : "Browseokay Agent";
  const std::string* raw_status = options.FindString("status");
  const std::string status =
      (raw_status && !raw_status->empty()) ? *raw_status : "Agent 正在操控";
  int ttl_ms = options.FindInt("ttlMs").value_or(300000);
  ttl_ms = std::clamp(ttl_ms, 3000, 600000);

  Space* space = ResolveWorkspaceControlSpace(
      opt_space_id.has_value() ? opt_space_id : selected_space_id, profile_id);
  if (!space) {
    base::DictValue res;
    res.Set("ok", true);
    res.Set("attached", false);
    return base::Value(std::move(res));
  }

  const int id = space->id();
  if (!temporary_control_leases_.contains(id) &&
      space->ownership() == "agent") {
    base::Value error;
    if (!EnsureAgentControl(*space, &error)) {
      return error;
    }
    space->SetAgentTaskState(status);
    NotifySpacesChanged();
    base::DictValue res;
    res.Set("ok", true);
    res.Set("attached", true);
    res.Set("spaceId", id);
    res.Set("temporary", false);
    return base::Value(std::move(res));
  }

  auto& lease = temporary_control_leases_[id];
  if (!lease) {
    lease = std::make_unique<TemporaryControlLease>();
    lease->prev_ownership = space->ownership();
    lease->prev_task_status = space->task_status();
  }
  lease->user_stopped = false;
  lease->explicit_session = true;
  lease->ttl = base::Milliseconds(ttl_ms);

  space->SetTemporaryAgentTitle(title);
  space->SetTaskStatus(TaskStatus::kRunning);
  space->SetOwnership("agent");
  space->SetUserInControl(false);
  space->SetAgentTaskState(status);
  lease->release_timer.Start(
      FROM_HERE, lease->ttl,
      base::BindOnce(&SpaceService::ReleaseTemporaryControlLease,
                     weak_factory_.GetWeakPtr(), id,
                     /*clear_stop_guard=*/true));
  NotifySpacesChanged();

  base::DictValue res;
  res.Set("ok", true);
  res.Set("attached", true);
  res.Set("spaceId", id);
  res.Set("temporary", true);
  res.Set("title", title);
  res.Set("status", status);
  return base::Value(std::move(res));
}

base::Value SpaceService::EndAgentControl(
    std::optional<int> selected_space_id,
    const base::DictValue& options) {
  std::optional<int> target_id = options.FindInt("spaceId");
  if (!target_id.has_value()) {
    target_id = selected_space_id;
  }
  std::string target_profile;
  if (const std::string* p = options.FindString("profileId"); p && !p->empty()) {
    target_profile = *p;
  }
  if (!target_id.has_value() || !temporary_control_leases_.contains(*target_id)) {
    target_id.reset();
    for (const auto& [sid, lease] : temporary_control_leases_) {
      Space* s = FindSpace(sid);
      if (target_profile.empty() || !s || s->profile_id() == target_profile) {
        target_id = sid;
        break;
      }
    }
  }
  base::DictValue res;
  res.Set("ok", true);
  if (target_id.has_value() && temporary_control_leases_.contains(*target_id)) {
    ReleaseTemporaryControlLease(*target_id, /*clear_stop_guard=*/true);
    res.Set("spaceId", *target_id);
    res.Set("released", true);
  } else {
    res.Set("released", false);
  }
  return base::Value(std::move(res));
}

base::Value SpaceService::BeginUserRecording(
    std::optional<int> selected_space_id,
    const base::DictValue& options) {
  std::optional<int> opt_space_id = options.FindInt("spaceId");
  std::optional<std::string> profile_id;
  if (const std::string* p = options.FindString("profileId"); p && !p->empty()) {
    profile_id = *p;
  }
  Space* space = ResolveWorkspaceControlSpace(
      opt_space_id.has_value() ? opt_space_id : selected_space_id, profile_id);
  if (!space || !space->browser()) {
    return ErrorResult("No active browser space available for recording.",
                       ego_errors::kTaskSpaceNotFound);
  }
  space->SetUserRecording(true);
  NotifySpacesChanged();
  base::DictValue res;
  res.Set("ok", true);
  res.Set("spaceId", space->id());
  res.Set("recording", true);
  return base::Value(std::move(res));
}

base::Value SpaceService::EndUserRecording(
    std::optional<int> selected_space_id,
    const base::DictValue& options) {
  std::optional<int> target_id = options.FindInt("spaceId");
  if (!target_id.has_value()) {
    target_id = selected_space_id;
  }
  base::DictValue res;
  res.Set("ok", true);
  res.Set("recording", false);
  if (target_id.has_value()) {
    if (Space* space = FindSpace(*target_id)) {
      space->SetUserRecording(false);
    }
    res.Set("spaceId", *target_id);
  } else {
    for (const auto& [id, space] : spaces_) {
      if (space) {
        space->SetUserRecording(false);
      }
    }
  }
  NotifySpacesChanged();
  return base::Value(std::move(res));
}

base::Value SpaceService::GetActiveBrowserContext(
    std::optional<int> selected_space_id,
    const base::DictValue& options) {
  std::optional<int> opt_space_id = options.FindInt("spaceId");
  std::optional<std::string> profile_id;
  if (const std::string* p = options.FindString("profileId"); p && !p->empty()) {
    profile_id = *p;
  }
  Space* space = ResolveWorkspaceControlSpace(
      opt_space_id.has_value() ? opt_space_id : selected_space_id, profile_id);
  base::DictValue res;
  res.Set("connected", true);
  if (!space || !space->browser()) {
    res.Set("url", "");
    res.Set("title", "");
    res.Set("tabs", base::ListValue());
    return base::Value(std::move(res));
  }
  content::WebContents* active = space->ActiveWebContents();
  res.Set("spaceId", space->id());
  res.Set("spaceName", space->name());
  res.Set("ownership", space->ownership());
  res.Set("url", active ? active->GetVisibleURL().spec() : std::string());
  res.Set("title", active ? base::UTF16ToUTF8(active->GetTitle()) : std::string());
  res.Set("tabs", space->ListTabs());
  return base::Value(std::move(res));
}

Space* SpaceService::GetActiveContextSpace(
    const std::optional<std::string>& profile_id) {
  return ResolveWorkspaceControlSpace(std::nullopt, profile_id);
}

bool SpaceService::AcquireWorkspaceAgentControl(
    std::optional<int> selected_space_id,
    const std::optional<std::string>& profile_id,
    const std::string& title,
    const std::string& status,
    base::Value* error_out) {
  Space* space = ResolveWorkspaceControlSpace(selected_space_id, profile_id);
  if (!space) {
    return true;
  }
  const int id = space->id();
  auto lease_it = temporary_control_leases_.find(id);
  if (lease_it != temporary_control_leases_.end() && lease_it->second) {
    TemporaryControlLease* lease = lease_it->second.get();
    if (lease->user_stopped) {
      if (error_out) {
        *error_out = ErrorResult("Agent control was stopped by the user.",
                                 ego_errors::kTaskSpaceInactive);
      }
      return false;
    }
    if (space->user_in_control()) {
      if (error_out) {
        *error_out = ErrorResult(
            EgoControlErrorMessage(space->user_in_control_reason()),
            ego_errors::kTaskSpaceUserInControl);
      }
      return false;
    }
    if (!lease->explicit_session) {
      lease->ttl = base::Milliseconds(1800);
      space->SetTemporaryAgentTitle(title);
    }
    space->SetAgentTaskState(status);
    lease->release_timer.Start(
        FROM_HERE, lease->ttl,
        base::BindOnce(&SpaceService::ReleaseTemporaryControlLease,
                       weak_factory_.GetWeakPtr(), id,
                       /*clear_stop_guard=*/true));
    NotifySpacesChanged();
    return true;
  }

  if (space->IsAssignedToAgent()) {
    if (!EnsureAgentControl(*space, error_out)) {
      return false;
    }
    space->SetAgentTaskState(status);
    NotifySpacesChanged();
    return true;
  }

  auto& lease = temporary_control_leases_[id];
  lease = std::make_unique<TemporaryControlLease>();
  lease->prev_ownership = space->ownership();
  lease->prev_task_status = space->task_status();
  lease->explicit_session = false;
  lease->ttl = base::Milliseconds(1800);

  space->SetTemporaryAgentTitle(title);
  space->SetTaskStatus(TaskStatus::kRunning);
  space->SetOwnership("agent");
  space->SetUserInControl(false);
  space->SetAgentTaskState(status);
  lease->release_timer.Start(
      FROM_HERE, lease->ttl,
      base::BindOnce(&SpaceService::ReleaseTemporaryControlLease,
                     weak_factory_.GetWeakPtr(), id,
                     /*clear_stop_guard=*/true));
  NotifySpacesChanged();
  return true;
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
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  const bool window_visible = space->browser()->GetWindow() &&
                              space->browser()->GetWindow()->IsVisible();
  if (!window_visible) {
    params.window_action = NavigateParams::WindowAction::kNoAction;
  }
  Navigate(&params);
  space->UpdateAgentKeepAlive();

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

  space->UpdateAgentKeepAlive();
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
                  result.error().message.empty() ? "Snapshot failed"
                                                 : result.error().message,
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
    double y,
    const std::optional<std::string>& label) {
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
    overlay->ShowMouseHighlight(x, y, label.value_or(""));
    return base::Value(base::NumberToString(space->id()) +
                       " mouse highlight shown.");
  }

  space->UpdateAgentKeepAlive();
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

base::Value SpaceService::MarkTaskSpaceError(
    std::optional<int> selected_space_id,
    const std::string& message) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  space->SetTaskStatus(TaskStatus::kFailed);
  space->SetTaskError(message);
  PersistSpace(*space);
  NotifySpacesChanged();
  return base::Value("task space marked as error.");
}

base::Value SpaceService::DeleteSpaces(const base::DictValue& options) {
  EnsureClosedSpacesLoaded();
  const std::string* scope = options.FindString("scope");
  const base::ListValue* ids = options.FindList("ids");
  const bool has_scope = scope && (*scope == "all" || *scope == "task");
  const bool has_ids = ids != nullptr;
  if (has_scope == has_ids || (scope && !has_scope)) {
    return ErrorResult(kDeleteSpacesUsage, ego_errors::kInvalidArgument);
  }
  if (has_ids) {
    for (const base::Value& id_value : *ids) {
      if (!id_value.is_int()) {
        return ErrorResult(kDeleteSpacesUsage, ego_errors::kInvalidArgument);
      }
    }
  }

  std::vector<int> candidates;
  if (has_ids) {
    for (const base::Value& id_value : *ids) {
      candidates.push_back(id_value.GetInt());
    }
  } else {
    for (const auto& [id, space] : spaces_) {
      if (!space) {
        continue;
      }
      if (*scope == "task" && !IsTaskSpace(*space)) {
        continue;
      }
      candidates.push_back(id);
    }
  }

  base::ListValue deleted;
  base::ListValue skipped_running;
  for (int id : candidates) {
    Space* space = FindSpace(id);
    if (!space) {
      continue;
    }
    // Batch close skips pinned spaces. deleteSpaces follows that rule.
    if (space->is_pinned()) {
      if (IsRunningTask(*space)) {
        skipped_running.Append(id);
      }
      continue;
    }
    if (IsRunningTask(*space)) {
      skipped_running.Append(id);
      continue;
    }
    space->SetPendingRemoval();
    space->SetCloseConfirmed();
    if (space->browser()) {
      if (!space->is_detached() &&
          (space->ownership() == "user" ||
           (space->browser()->GetWindow() &&
            space->browser()->GetWindow()->IsVisible()))) {
        Space* fallback_parked = nullptr;
        for (const auto& [sid, s] : spaces_) {
          if (s && sid != id && s->profile_id() == space->profile_id() &&
              s->ownership() == "user" && !s->is_detached() &&
              !s->browser() && s->has_parked_tabs()) {
            fallback_parked = s.get();
            break;
          }
        }
        if (fallback_parked &&
            SwapStageSpace(space->browser(), space, fallback_parked,
                           /*ensure_ntp_if_empty=*/true)) {
          space->ClearParkedTabs();
          DeletePrivateDownloadDirectory(*space);
          RemoveClosedRecord(*space);
          temporary_control_leases_.erase(id);
          spaces_.erase(id);
          EraseSpaceFromOrder(id);
          SyncStageForProfile(fallback_parked->profile_id(),
                              fallback_parked->id(), /*activate_active=*/false);
          deleted.Append(id);
          continue;
        }
      }
      if (UnloadController* unload = UnloadController::From(space->browser())) {
        unload->set_force_skip_warning_user_on_close(true);
      }
      if (ui::BaseWindow* window = space->browser()->GetWindow()) {
        window->Close();
      }
    } else {
      space->ClearParkedTabs();
      DeletePrivateDownloadDirectory(*space);
      RemoveClosedRecord(*space);
      temporary_control_leases_.erase(id);
      spaces_.erase(id);
      EraseSpaceFromOrder(id);
    }
    deleted.Append(id);
  }

  base::DictValue result;
  result.Set("deletedSpaceIds", std::move(deleted));
  result.Set("skippedRunningSpaceIds", std::move(skipped_running));
  NotifySpacesChanged();
  return base::Value(std::move(result));
}

base::Value SpaceService::ShowAgentGesture(
    std::optional<int> selected_space_id,
    const base::DictValue& command) {
  const std::string* type = command.FindString("type");
  std::optional<double> x;
  std::optional<double> y;
  std::optional<double> delta_x;
  std::optional<double> delta_y;
  const bool numbers_ok = ReadOptionalFinite(command, "x", &x) &&
                          ReadOptionalFinite(command, "y", &y) &&
                          ReadOptionalFinite(command, "deltaX", &delta_x) &&
                          ReadOptionalFinite(command, "deltaY", &delta_y) &&
                          PairPresent(x, y);
  bool shape_ok = false;
  std::string label = type ? *type : "";
  if (numbers_ok && type) {
    if (*type == "point") {
      shape_ok = x.has_value() && y.has_value();
      label = "point";
    } else if (*type == "press") {
      shape_ok = true;
      label = "press";
    } else if (*type == "scroll") {
      shape_ok = true;
      label = "scroll";
    } else if (*type == "write") {
      const base::Value* chars = command.Find("chars");
      shape_ok = !chars || chars->is_string();
      if (const std::string* text = command.FindString("chars")) {
        label = *text;
      } else {
        label = "write";
      }
    } else if (*type == "key") {
      shape_ok = true;
      label = "key";
    } else if (*type == "think") {
      const std::string* think = command.FindString("label");
      shape_ok = think != nullptr;
      label = think ? *think : "";
    } else if (*type == "outcome") {
      shape_ok = command.FindBool("ok").has_value();
      label = command.FindBool("ok").value_or(false) ? "ok" : "failed";
    }
  }
  if (!shape_ok) {
    return ErrorResult(kGestureUsage, ego_errors::kInvalidArgument);
  }

  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    return error;
  }
  if (!EnsureAgentControl(*space, &error)) {
    return error;
  }
  if (SpaceOverlayView* overlay = space->overlay()) {
    overlay->ShowAgentGesture(*type, label, x, y);
  } else if (x.has_value() && y.has_value()) {
    AnimationHighlightMouseToPosition(selected_space_id, *x, *y, label);
  }
  (void)delta_x;
  (void)delta_y;
  return base::Value(base::NumberToString(space->id()) +
                     " agent gesture shown.");
}

void SpaceService::SetSpacePinned(int id, bool pinned) {
  SetPinned(id, pinned);
}

void SpaceService::SetPinned(int space_id, bool pinned) {
  Space* space = FindSpace(space_id);
  if (!space || space->is_pinned() == pinned) {
    return;
  }
  space->SetPinned(pinned);
  PersistSpace(*space);
  if (!space->browser()) {
    RememberClosedSpace(*space);
  }
  NotifySpacesChanged();
}

bool SpaceService::RenameSpace(int id, const std::string& name) {
  Space* space = FindSpace(id);
  if (!space || name.empty() || IsNameInUse(name, id)) {
    NotifySpacesChanged();
    return false;
  }
  space->SetName(name);
  PersistSpace(*space);
  if (!space->browser()) {
    RememberClosedSpace(*space);
  }
  NotifySpacesChanged();
  return true;
}

void SpaceService::EnsureSpaceOrderLoaded() {
  if (space_order_loaded_) {
    return;
  }
  if (!g_browser_process || !g_browser_process->local_state()) {
    return;
  }
  PrefService* local_state = g_browser_process->local_state();
  if (!local_state->FindPreference(kSpaceOrderPref)) {
    return;
  }
  space_order_loaded_ = true;
  space_order_.clear();
  std::unordered_set<int> seen;
  for (const base::Value& item : local_state->GetList(kSpaceOrderPref)) {
    if (item.is_int()) {
      const int id = item.GetInt();
      if (id > 0 && seen.insert(id).second) {
        space_order_.push_back(id);
      }
    }
  }
}

void SpaceService::PersistSpaceOrder() {
  if (!g_browser_process || !g_browser_process->local_state()) {
    return;
  }
  PrefService* local_state = g_browser_process->local_state();
  if (!local_state->FindPreference(kSpaceOrderPref)) {
    return;
  }
  base::ListValue list;
  for (int id : space_order_) {
    list.Append(id);
  }
  local_state->SetList(kSpaceOrderPref, std::move(list));
}

void SpaceService::AppendSpaceToOrder(int id) {
  if (id <= 0) {
    return;
  }
  EnsureSpaceOrderLoaded();
  if (std::ranges::find(space_order_, id) != space_order_.end()) {
    return;
  }
  space_order_.push_back(id);
  PersistSpaceOrder();
}

void SpaceService::EraseSpaceFromOrder(int id) {
  EnsureSpaceOrderLoaded();
  if (std::erase(space_order_, id) > 0) {
    PersistSpaceOrder();
  }
}

bool SpaceService::ReorderSpaces(const std::vector<int>& ordered_ids) {
  EnsureClosedSpacesLoaded();
  EnsureSpaceOrderLoaded();
  std::vector<int> next_order;
  next_order.reserve(spaces_.size());
  std::unordered_set<int> seen;
  for (int id : ordered_ids) {
    if (id > 0 && FindSpace(id) && seen.insert(id).second) {
      next_order.push_back(id);
    }
  }
  for (int id : space_order_) {
    if (id > 0 && seen.insert(id).second) {
      next_order.push_back(id);
    }
  }
  for (const auto& [id, space] : spaces_) {
    if (id > 0 && space && seen.insert(id).second) {
      next_order.push_back(id);
    }
  }
  if (next_order == space_order_) {
    return false;
  }
  space_order_ = std::move(next_order);
  PersistSpaceOrder();
  NotifySpacesChanged();
  return true;
}

void SpaceService::CloseSpaces(bool task_only,
                               BrowserWindowInterface* keep_open) {
  EnsureClosedSpacesLoaded();
  const std::optional<std::string> scope_profile =
      keep_open ? std::optional<std::string>(ProfileIdForBrowserPtr(keep_open))
                : std::nullopt;
  std::vector<int> ids;
  for (const auto& [id, space] : spaces_) {
    if (!space || space->is_pinned() || !space->has_live_tabs()) {
      continue;
    }
    if (scope_profile.has_value() && space->profile_id() != *scope_profile) {
      continue;
    }
    if (task_only != IsTaskSpace(*space)) {
      continue;
    }
    // 只留用户点清理时所在的那一扇。其它窗口即使也可见（会话恢复、
    // 未停靠）也要关；不能用「凡是可见就跳过」，否则一扇都关不掉。
    if (!task_only && keep_open && space->browser() == keep_open) {
      continue;
    }
    if (!task_only && !keep_open && space->browser() &&
        space->browser()->GetWindow() &&
        space->browser()->GetWindow()->IsActive()) {
      continue;
    }
    ids.push_back(id);
  }
  if (!task_only && !ids.empty()) {
    last_closed_spaces_.clear();
    for (int id : ids) {
      if (const Space* sp = FindSpace(id)) {
        last_closed_spaces_.push_back(CaptureUndoSnapshot(*sp));
      }
    }
    ++undo_token_;
  }
  bool removed_parked = false;
  for (int id : ids) {
    Space* space = FindSpace(id);
    if (!space || space->is_pinned() || !space->has_live_tabs()) {
      continue;
    }
    if (task_only && IsRunningTask(*space)) {
      space->SetTaskStatus(TaskStatus::kFailed);
    }
    if (space->browser()) {
      // 批量清理是用户已经确认的关闭，不再被 beforeunload 对话框拦住。
      if (UnloadController* unload = UnloadController::From(space->browser())) {
        unload->set_force_skip_warning_user_on_close(true);
      }
      space->SetCloseConfirmed();
      space->SetPendingRemoval();
      if (ui::BaseWindow* window = space->browser()->GetWindow()) {
        window->Close();
      }
    } else {
      space->ClearParkedTabs();
      DeletePrivateDownloadDirectory(*space);
      RemoveClosedRecord(*space);
      temporary_control_leases_.erase(id);
      spaces_.erase(id);
      EraseSpaceFromOrder(id);
      removed_parked = true;
    }
  }
  if (removed_parked) {
    NotifySpacesChanged();
  }
}

void SpaceService::CloseOtherSpaces(BrowserWindowInterface* host_browser,
                                    int keep_space_id) {
  EnsureClosedSpacesLoaded();
  std::optional<std::string> scope_profile;
  if (const Space* keep = FindSpace(keep_space_id)) {
    scope_profile = keep->profile_id();
  } else if (host_browser) {
    scope_profile = ProfileIdForBrowserPtr(host_browser);
  }
  if (Space* keep = FindSpace(keep_space_id);
      keep && !keep->browser() && !keep->is_detached() &&
      keep->ownership() == "user" && host_browser &&
      ProfileIdForBrowserPtr(host_browser) == keep->profile_id()) {
    SwapStageSpace(host_browser, FindSpaceByBrowser(host_browser), keep,
                   /*ensure_ntp_if_empty=*/true);
  }
  std::vector<int> ids;
  for (const auto& [id, space] : spaces_) {
    if (!space || space->is_pinned() || !space->has_live_tabs() ||
        IsTaskSpace(*space)) {
      continue;
    }
    if (scope_profile.has_value() && space->profile_id() != *scope_profile) {
      continue;
    }
    if (id == keep_space_id ||
        (host_browser && space->browser() == host_browser)) {
      continue;
    }
    ids.push_back(id);
  }
  if (ids.empty()) {
    return;
  }
  last_closed_spaces_.clear();
  for (int id : ids) {
    if (const Space* sp = FindSpace(id)) {
      last_closed_spaces_.push_back(CaptureUndoSnapshot(*sp));
    }
  }
  ++undo_token_;
  bool removed_parked = false;
  for (int id : ids) {
    Space* space = FindSpace(id);
    if (!space || !space->has_live_tabs()) {
      continue;
    }
    if (space->browser() && space->browser()->GetWindow()) {
      if (UnloadController* unload = UnloadController::From(space->browser())) {
        unload->set_force_skip_warning_user_on_close(true);
      }
      space->SetCloseConfirmed();
      space->SetPendingRemoval();
      space->browser()->GetWindow()->Close();
    } else {
      space->ClearParkedTabs();
      DeletePrivateDownloadDirectory(*space);
      RemoveClosedRecord(*space);
      temporary_control_leases_.erase(id);
      spaces_.erase(id);
      EraseSpaceFromOrder(id);
      removed_parked = true;
    }
  }
  if (removed_parked) {
    NotifySpacesChanged();
  }
}

void SpaceService::CloseSpaceWithUndo(int space_id) {
  EnsureClosedSpacesLoaded();
  Space* space = FindSpace(space_id);
  if (!space || !space->has_live_tabs()) {
    return;
  }
  last_closed_spaces_.clear();
  last_closed_spaces_.push_back(CaptureUndoSnapshot(*space));
  ++undo_token_;
  if (!space->browser()) {
    space->ClearParkedTabs();
    DeletePrivateDownloadDirectory(*space);
    RemoveClosedRecord(*space);
    temporary_control_leases_.erase(space_id);
    spaces_.erase(space_id);
    EraseSpaceFromOrder(space_id);
    NotifySpacesChanged();
    return;
  }
  if (!space->is_detached() &&
      (space->ownership() == "user" ||
       (space->browser()->GetWindow() &&
        space->browser()->GetWindow()->IsVisible()))) {
    Space* next_parked = nullptr;
    for (int sid : OrderedVisibleSpaceIdsForProfile(space->profile_id())) {
      if (Space* cand = FindSpace(sid);
          cand && sid != space_id && cand->ownership() == "user" &&
          !cand->is_detached() && !cand->browser() && cand->has_parked_tabs()) {
        next_parked = cand;
        break;
      }
    }
    if (!next_parked) {
      for (const auto& [sid, s] : spaces_) {
        if (s && sid != space_id && s->profile_id() == space->profile_id() &&
            s->ownership() == "user" && !s->is_detached() && !s->browser() &&
            s->has_parked_tabs()) {
          next_parked = s.get();
          break;
        }
      }
    }
    if (next_parked &&
        SwapStageSpace(space->browser(), space, next_parked,
                       /*ensure_ntp_if_empty=*/true)) {
      space->ClearParkedTabs();
      DeletePrivateDownloadDirectory(*space);
      RemoveClosedRecord(*space);
      temporary_control_leases_.erase(space_id);
      spaces_.erase(space_id);
      EraseSpaceFromOrder(space_id);
      SyncStageForProfile(next_parked->profile_id(), next_parked->id(),
                          /*activate_active=*/true);
      NotifySpacesChanged();
      return;
    }
  }
  if (UnloadController* unload = UnloadController::From(space->browser())) {
    unload->set_force_skip_warning_user_on_close(true);
  }
  space->SetCloseConfirmed();
  space->SetPendingRemoval();
  if (ui::BaseWindow* win = space->browser()->GetWindow()) {
    win->Close();
  }
}

UndoCloseInfo SpaceService::GetUndoCloseInfo() const {
  UndoCloseInfo info;
  info.token = undo_token_;
  info.count = static_cast<int>(last_closed_spaces_.size());
  if (!last_closed_spaces_.empty()) {
    info.label = last_closed_spaces_.front().name;
  }
  return info;
}

UndoCloseInfo SpaceService::GetUndoCloseInfoForProfile(
    const std::string& profile_id) const {
  if (last_closed_spaces_.empty()) {
    return {};
  }
  if (!profile_id.empty() && !last_closed_spaces_.front().profile_id.empty() &&
      last_closed_spaces_.front().profile_id != profile_id) {
    return {};
  }
  return GetUndoCloseInfo();
}

int SpaceService::UndoLastCloseSpaces(BrowserWindowInterface* host_browser) {
  if (last_closed_spaces_.empty()) {
    return 0;
  }
  EnsureClosedSpacesLoaded();
  std::vector<ClosedSpaceSnapshot> batch = std::move(last_closed_spaces_);
  last_closed_spaces_.clear();
  ++undo_token_;

  const bool keep_overview_on_stage =
      host_browser && IsSpacesManagerOpen(host_browser);
  const std::string host_pid =
      host_browser ? ProfileIdForBrowserPtr(host_browser) : "Default";
  gfx::Rect stage_bounds = StageBoundsForProfile(host_pid);
  if (host_browser && host_browser->GetWindow()) {
    const gfx::Rect hb = host_browser->GetWindow()->GetBounds();
    if (!hb.IsEmpty()) {
      stage_bounds = hb;
    }
  }

  int restored_count = 0;
  std::unordered_set<std::string> touched_profiles;
  for (const ClosedSpaceSnapshot& snap : batch) {
    Space* existing = snap.id > 0 ? FindSpace(snap.id) : nullptr;
    if (existing &&
        (existing->pending_removal() || existing->has_live_tabs())) {
      existing = nullptr;
    }
    const std::string snap_pid =
        existing ? existing->profile_id()
                 : (snap.profile_id.empty() ? host_pid : snap.profile_id);
    const bool use_parked_single_window =
        (!existing || (!existing->is_detached() &&
                       existing->ownership() == "user")) &&
        snap.ownership != "agent" &&
        FindStageBrowserForProfile(snap_pid) != nullptr;
    if (use_parked_single_window) {
      base::Value err;
      Profile* profile = ResolveProfile(snap_pid, &err);
      if (!profile && host_browser) {
        profile = host_browser->GetProfile();
      }
      if (!profile) {
        continue;
      }
      Space* restored_space = existing;
      if (!restored_space) {
        int restored_id =
            (snap.id > 0 && !FindSpace(snap.id)) ? snap.id : next_id_++;
        next_id_ = std::max(next_id_, restored_id + 1);
        std::string name = snap.name.empty() ? "Space" : snap.name;
        if (IsNameInUse(name, std::nullopt)) {
          for (int n = 2; n < 10000; ++n) {
            std::string candidate = name + " " + base::NumberToString(n);
            if (!IsNameInUse(candidate, std::nullopt)) {
              name = std::move(candidate);
              break;
            }
          }
        }
        const std::string profile_basename =
            profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
        restored_space = RegisterSpace(
            restored_id, std::move(name), /*created_by=*/"user",
            /*ownership=*/"user", profile_basename,
            ProfileDisplayName(profile), nullptr);
        if (restored_space && snap.pinned) {
          restored_space->SetPinned(true);
          PersistSpace(*restored_space);
        }
      } else {
        RemoveClosedRecord(*restored_space);
      }
      if (restored_space) {
        std::vector<ParkedTab> parked;
        for (const std::string& raw_url : snap.urls) {
          GURL u(raw_url);
          if (!u.is_valid()) {
            continue;
          }
          std::unique_ptr<content::WebContents> wc =
              content::WebContents::Create(content::WebContents::CreateParams(
                  profile->GetOriginalProfile()));
          if (wc) {
            wc->GetController().LoadURL(u, content::Referrer(),
                                        ui::PAGE_TRANSITION_LINK, std::string());
            wc->WasHidden();
            ParkedTab pt;
            pt.contents = std::move(wc);
            parked.push_back(std::move(pt));
          }
        }
        restored_space->SetParkedTabs(std::move(parked), snap.active_index, {});
        touched_profiles.insert(restored_space->profile_id());
        ++restored_count;
      }
      continue;
    }

    BrowserWindowInterface* browser = nullptr;
    Space* restored_space = nullptr;
    if (existing) {
      browser = EnsureSpaceWindow(existing, /*activate=*/false);
      restored_space = existing;
      touched_profiles.insert(existing->profile_id());
    } else {
      base::Value err;
      Profile* profile = ResolveProfile(
          snap.profile_id.empty() ? std::nullopt
                                  : std::optional<std::string>(snap.profile_id),
          &err);
      if (!profile && host_browser) {
        profile = host_browser->GetProfile();
      }
      if (!profile) {
        continue;
      }
      BrowserWindowCreateParams create_params(profile,
                                              /*from_user_gesture=*/true);
      create_params.should_trigger_session_restore = false;
      create_params.omit_from_session_restore = false;
      create_params.initial_show_state =
          keep_overview_on_stage ? ui::mojom::WindowShowState::kInactive
                                 : ui::mojom::WindowShowState::kNormal;
      browser = CreateBrowserWindow(std::move(create_params));
      if (!browser) {
        continue;
      }
      if (ui::BaseWindow* nw = browser->GetWindow();
          nw && !stage_bounds.IsEmpty() && !nw->IsFullscreen()) {
        nw->SetBounds(stage_bounds);
      }
      int restored_id = (snap.id > 0 && !FindSpace(snap.id)) ? snap.id : next_id_++;
      next_id_ = std::max(next_id_, restored_id + 1);
      std::string name = snap.name.empty() ? "Space" : snap.name;
      if (IsNameInUse(name, std::nullopt)) {
        for (int n = 2; n < 10000; ++n) {
          std::string candidate = name + " " + base::NumberToString(n);
          if (!IsNameInUse(candidate, std::nullopt)) {
            name = std::move(candidate);
            break;
          }
        }
      }
      const std::string profile_basename =
          profile->GetOriginalProfile()->GetPath().BaseName().AsUTF8Unsafe();
      restored_space = RegisterSpace(
          restored_id, std::move(name), /*created_by=*/"user",
          snap.ownership == "agent" ? "user"
                                    : (snap.ownership.empty() ? "user"
                                                              : snap.ownership),
          profile_basename, ProfileDisplayName(profile), browser);
      if (restored_space && snap.pinned) {
        restored_space->SetPinned(true);
        PersistSpace(*restored_space);
      }
      touched_profiles.insert(profile_basename);
    }

    if (browser && browser->GetTabStripModel()) {
      TabStripModel* model = browser->GetTabStripModel();
      for (size_t i = 0; i < snap.urls.size(); ++i) {
        GURL u(snap.urls[i]);
        if (!u.is_valid()) {
          continue;
        }
        NavigateParams nav(browser, u, ui::PAGE_TRANSITION_LINK);
        nav.disposition = (i == 0 && model->count() == 1)
                              ? WindowOpenDisposition::kCurrentTab
                              : WindowOpenDisposition::kNewBackgroundTab;
        nav.window_action = NavigateParams::WindowAction::kNoAction;
        Navigate(&nav);
      }
      if (model->count() > 0 && snap.active_index >= 0 &&
          snap.active_index < model->count()) {
        model->ActivateTabAt(snap.active_index);
      }
    }
    ++restored_count;
  }

  for (const std::string& pid : touched_profiles) {
    SyncStageForProfile(pid, /*preferred_space_id=*/0,
                        /*activate_active=*/!keep_overview_on_stage);
  }
  NotifySpacesChanged();
  return restored_count;
}

bool SpaceService::MoveTabsToSpace(BrowserWindowInterface* host_browser,
                                   int source_space_id,
                                   const std::vector<int>& tab_indices,
                                   int target_space_id) {
  EnsureClosedSpacesLoaded();
  Space* source_space =
      source_space_id > 0
          ? FindSpace(source_space_id)
          : (host_browser ? FindSpaceByBrowser(host_browser) : nullptr);
  Space* target_space = FindSpace(target_space_id);
  if (!source_space || !target_space || source_space == target_space ||
      !source_space->browser() ||
      !source_space->browser()->GetTabStripModel()) {
    return false;
  }
  TabStripModel* source_model = source_space->browser()->GetTabStripModel();
  std::vector<int> valid_indices;
  std::vector<GURL> urls;
  std::unordered_set<int> seen_idx;
  for (int idx : tab_indices) {
    if (idx >= 0 && idx < source_model->count() && seen_idx.insert(idx).second) {
      if (content::WebContents* wc = source_model->GetWebContentsAt(idx)) {
        const GURL u = wc->GetVisibleURL();
        if (u.is_valid()) {
          valid_indices.push_back(idx);
          urls.push_back(u);
        }
      }
    }
  }
  if (urls.empty()) {
    return false;
  }

  const bool target_is_parked_stage =
      !target_space->browser() && !target_space->is_detached() &&
      target_space->ownership() == "user" &&
      FindStageBrowserForProfile(target_space->profile_id()) != nullptr;
  if (target_is_parked_stage) {
    base::Value err;
    Profile* target_profile = ResolveProfile(target_space->profile_id(), &err);
    if (!target_profile) {
      return false;
    }
    int active_idx = 0;
    std::vector<ParkedTabGroup> groups;
    std::vector<ParkedTab> parked =
        target_space->TakeParkedTabs(&active_idx, &groups);
    for (const GURL& u : urls) {
      std::unique_ptr<content::WebContents> wc =
          content::WebContents::Create(content::WebContents::CreateParams(
              target_profile->GetOriginalProfile()));
      if (wc) {
        wc->GetController().LoadURL(u, content::Referrer(),
                                    ui::PAGE_TRANSITION_LINK, std::string());
        wc->WasHidden();
        ParkedTab pt;
        pt.contents = std::move(wc);
        parked.push_back(std::move(pt));
      }
    }
    target_space->SetParkedTabs(std::move(parked), active_idx, std::move(groups));
  } else {
    const bool target_was_closed = (target_space->browser() == nullptr);
    BrowserWindowInterface* target_browser =
        EnsureSpaceWindow(target_space, /*activate=*/false);
    if (!target_browser || !target_browser->GetTabStripModel()) {
      return false;
    }
    const bool keep_overview_on_stage =
        host_browser && IsSpacesManagerOpen(host_browser);
    if (target_was_closed) {
      SyncStageForProfile(target_space->profile_id(), /*preferred_space_id=*/0,
                          /*activate_active=*/!keep_overview_on_stage);
    }

    TabStripModel* target_model = target_browser->GetTabStripModel();
    for (size_t i = 0; i < urls.size(); ++i) {
      NavigateParams nav(target_browser, urls[i], ui::PAGE_TRANSITION_LINK);
      nav.disposition =
          (target_was_closed && i == 0 && target_model->count() == 1)
              ? WindowOpenDisposition::kCurrentTab
              : WindowOpenDisposition::kNewBackgroundTab;
      nav.window_action = NavigateParams::WindowAction::kNoAction;
      Navigate(&nav);
    }
  }

  // Close moved tabs in source window, keeping at least 1 tab so the host
  // Space window stays alive (without leaving moved tabs duplicated).
  if (static_cast<int>(valid_indices.size()) < source_model->count()) {
    std::vector<int> sorted = valid_indices;
    std::sort(sorted.rbegin(), sorted.rend());
    for (int idx : sorted) {
      if (idx >= 0 && idx < source_model->count() && source_model->count() > 1) {
        source_model->CloseWebContentsAt(idx, TabCloseTypes::CLOSE_NONE);
      }
    }
  } else {
    while (source_model->count() > 1) {
      source_model->CloseWebContentsAt(source_model->count() - 1,
                                       TabCloseTypes::CLOSE_NONE);
    }
    if (source_model->count() == 1) {
      NavigateParams nav(source_space->browser(), GURL("chrome://newtab/"),
                         ui::PAGE_TRANSITION_LINK);
      nav.disposition = WindowOpenDisposition::kCurrentTab;
      nav.window_action = NavigateParams::WindowAction::kNoAction;
      Navigate(&nav);
    }
  }

  NotifySpacesChanged();
  return true;
}

void SpaceService::CycleSpace(BrowserWindowInterface* current, bool forward) {
  if (current && !IsSpaceEligibleBrowser(current)) {
    return;
  }
  EnsureClosedSpacesLoaded();
  if (current) {
    EnsureBrowserIsSpace(current);
  }
  const std::string profile_id =
      current ? ProfileIdForBrowserPtr(current) : "Default";
  AdoptOpenBrowsersForProfile(profile_id);
  std::vector<int> ids = OrderedVisibleSpaceIdsForProfile(profile_id);
  if (ids.empty()) {
    return;
  }
  int current_id = -1;
  if (current) {
    if (Space* here = FindSpaceByBrowser(current)) {
      current_id = here->id();
    }
  }
  int next = forward ? ids.front() : ids.back();
  for (size_t i = 0; i < ids.size(); ++i) {
    if (ids[i] == current_id) {
      const size_t step = forward ? 1 : ids.size() - 1;
      next = ids[(i + step) % ids.size()];
      break;
    }
  }
  SwitchToSpaceFrom(current, next);
}

void SpaceService::SelectSpaceByIndex(BrowserWindowInterface* current,
                                      int index) {
  if (index < 0 || (current && !IsSpaceEligibleBrowser(current))) {
    return;
  }
  EnsureClosedSpacesLoaded();
  if (current) {
    EnsureBrowserIsSpace(current);
  }
  const std::string profile_id =
      current ? ProfileIdForBrowserPtr(current) : "Default";
  AdoptOpenBrowsersForProfile(profile_id);
  std::vector<int> ids = OrderedVisibleSpaceIdsForProfile(profile_id);
  if (static_cast<size_t>(index) >= ids.size()) {
    return;
  }
  SwitchToSpaceFrom(current, ids[index]);
}

BrowserWindowInterface* SpaceService::EnsureSpaceWindow(Space* space,
                                                       bool activate) {
  if (!space) {
    return nullptr;
  }
  if (space->browser()) {
    if (activate) {
      if (!space->is_detached()) {
        SyncStageForProfile(space->profile_id(), space->id(),
                            /*activate_active=*/true);
      } else if (ui::BaseWindow* window = space->browser()->GetWindow()) {
        window->Show();
        window->Activate();
      }
    }
    return space->browser();
  }
  base::Value error;
  Profile* profile = ResolveProfile(space->profile_id(), &error);
  if (!profile) {
    return nullptr;
  }
  BrowserWindowCreateParams create_params(profile, /*from_user_gesture=*/true);
  create_params.should_trigger_session_restore = false;
  create_params.omit_from_session_restore = false;
  create_params.initial_show_state = activate
                                         ? ui::mojom::WindowShowState::kNormal
                                         : ui::mojom::WindowShowState::kInactive;
  BrowserWindowInterface* browser =
      CreateBrowserWindow(std::move(create_params));
  if (!browser) {
    return nullptr;
  }
  if (space->has_parked_tabs()) {
    int target_active_idx = 0;
    std::vector<ParkedTabGroup> incoming_groups;
    std::vector<ParkedTab> incoming =
        space->TakeParkedTabs(&target_active_idx, &incoming_groups);
    TabStripModel* model = browser->GetTabStripModel();
    std::vector<content::WebContents*> incoming_wcs;
    std::vector<bool> incoming_pinned;
    std::vector<int> incoming_group_idx;
    if (model) {
      for (ParkedTab& pt : incoming) {
        if (!pt.contents) {
          continue;
        }
        incoming_wcs.push_back(pt.contents.get());
        incoming_pinned.push_back(pt.pinned);
        incoming_group_idx.push_back(pt.group_index);
        model->InsertWebContentsAt(model->count(), std::move(pt.contents),
                                   AddTabTypes::ADD_NONE);
      }
      for (size_t i = 0; i < incoming_wcs.size(); ++i) {
        if (incoming_pinned[i]) {
          if (int idx = model->GetIndexOfWebContents(incoming_wcs[i]);
              idx != TabStripModel::kNoTab) {
            model->SetTabPinned(idx, true);
          }
        }
      }
      for (size_t g = 0; g < incoming_groups.size(); ++g) {
        std::vector<int> indices;
        for (size_t i = 0; i < incoming_wcs.size(); ++i) {
          if (incoming_group_idx[i] == static_cast<int>(g)) {
            if (int idx = model->GetIndexOfWebContents(incoming_wcs[i]);
                idx != TabStripModel::kNoTab) {
              indices.push_back(idx);
            }
          }
        }
        if (!indices.empty()) {
          std::sort(indices.begin(), indices.end());
          tab_groups::TabGroupId new_gid = model->AddToNewGroup(indices);
          if (TabGroupModel* gm = model->group_model()) {
            if (TabGroup* tg = gm->GetTabGroup(new_gid)) {
              tg->SetVisualData(incoming_groups[g].visual_data);
            }
          }
        }
      }
      if (!incoming_wcs.empty()) {
        int act_i = std::clamp(target_active_idx, 0,
                               static_cast<int>(incoming_wcs.size()) - 1);
        if (int idx = model->GetIndexOfWebContents(incoming_wcs[act_i]);
            idx != TabStripModel::kNoTab) {
          model->ActivateTabAt(idx);
        }
      }
    }
  }
  if (TabStripModel* model = browser->GetTabStripModel();
      !model || model->count() == 0) {
    NavigateParams blank(browser, GURL("about:blank"),
                         ui::PAGE_TRANSITION_TYPED);
    blank.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&blank);
  }
  space->AttachBrowser(browser);
  RemoveClosedRecord(*space);
  PersistSpace(*space);
  if (ui::BaseWindow* window = browser->GetWindow()) {
    if (activate) {
      window->Show();
      window->Activate();
    } else {
      window->ShowInactive();
    }
  }
  RequestAttachSpaceOverlay(browser);
  return browser;
}

Profile* SpaceService::ProfileForSpace(const Space& space) {
  if (space.browser() && space.browser()->GetProfile()) {
    return space.browser()->GetProfile()->GetOriginalProfile();
  }
  base::Value error;
  return ResolveProfile(space.profile_id(), &error);
}

void SpaceService::EnsureClosedSpacesLoaded() {
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    return;
  }
  for (Profile* profile :
       g_browser_process->profile_manager()->GetLoadedProfiles()) {
    if (!profile) {
      continue;
    }
    profile = profile->GetOriginalProfile();
    const std::string profile_basename =
        profile->GetPath().BaseName().AsUTF8Unsafe();
    if (!closed_loaded_profiles_.insert(profile_basename).second) {
      continue;
    }
    PrefService* prefs = profile->GetPrefs();
    if (!prefs || !prefs->FindPreference(kClosedSpacesPref)) {
      continue;
    }
    for (const base::Value& item : prefs->GetList(kClosedSpacesPref)) {
      if (!item.is_dict()) {
        continue;
      }
      const base::DictValue& dict = item.GetDict();
      const std::optional<int> id = dict.FindInt("id");
      if (!id.has_value() || *id <= 0 || FindSpace(*id)) {
        continue;
      }
      const std::string* name = dict.FindString("name");
      const std::string* created_by = dict.FindString("createdBy");
      const std::string* ownership = dict.FindString("ownership");
      Space* raw = RegisterSpace(
          *id, name ? *name : std::string(),
          created_by ? *created_by : "user",
          ownership ? *ownership : "user", profile_basename,
          ProfileDisplayName(profile), nullptr);
      if (dict.FindBool("pinned").value_or(false)) {
        raw->SetPinned(true);
      }
      const std::optional<int> status = dict.FindInt("taskStatus");
      if (status.has_value() &&
          *status >= static_cast<int>(TaskStatus::kNone) &&
          *status <= static_cast<int>(TaskStatus::kFailed)) {
        TaskStatus restored_status = static_cast<TaskStatus>(*status);
        if (restored_status == TaskStatus::kRunning ||
            restored_status == TaskStatus::kNeedAction) {
          restored_status = TaskStatus::kNone;
        }
        raw->SetTaskStatus(restored_status);
      }
    }
  }
}

void SpaceService::RememberClosedSpace(const Space& space) {
  Profile* profile = ProfileForSpace(space);
  if (!profile || !profile->GetPrefs() ||
      !profile->GetPrefs()->FindPreference(kClosedSpacesPref)) {
    return;
  }
  PrefService* prefs = profile->GetPrefs();
  base::ListValue list = prefs->GetList(kClosedSpacesPref).Clone();
  list.EraseIf([&](const base::Value& item) {
    return item.is_dict() && item.GetDict().FindInt("id") == space.id();
  });
  base::DictValue dict;
  dict.Set("id", space.id());
  dict.Set("name", space.name());
  dict.Set("createdBy", space.created_by());
  dict.Set("ownership", space.ownership());
  dict.Set("pinned", space.is_pinned());
  dict.Set("taskStatus", static_cast<int>(space.task_status()));
  list.Append(std::move(dict));
  prefs->SetList(kClosedSpacesPref, std::move(list));
}

void SpaceService::RemoveClosedRecord(const Space& space) {
  Profile* profile = ProfileForSpace(space);
  if (!profile || !profile->GetPrefs() ||
      !profile->GetPrefs()->FindPreference(kClosedSpacesPref)) {
    return;
  }
  PrefService* prefs = profile->GetPrefs();
  base::ListValue list = prefs->GetList(kClosedSpacesPref).Clone();
  const size_t before = list.size();
  list.EraseIf([&](const base::Value& item) {
    return item.is_dict() && item.GetDict().FindInt("id") == space.id();
  });
  if (list.size() != before) {
    prefs->SetList(kClosedSpacesPref, std::move(list));
  }
}

void SpaceService::FillTotpForAgent(std::optional<int> selected_space_id,
                                    std::optional<std::string> account_hint,
                                    ValueCallback callback) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    std::move(callback).Run(std::move(error));
    return;
  }
  if (!EnsureAgentControl(*space, &error)) {
    std::move(callback).Run(std::move(error));
    return;
  }

  space->UpdateAgentKeepAlive();
  content::WebContents* contents = space->ActiveWebContents();
  if (!contents || !contents->GetPrimaryMainFrame() ||
      !contents->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    std::move(callback).Run(ErrorResult(
        contents ? "Active web contents frame unavailable"
                 : "No active web contents",
        ego_errors::kWebContentsUnavailable));
    return;
  }

  Profile* profile = ProfileForSpace(*space);
  if (!profile) {
    profile = Profile::FromBrowserContext(contents->GetBrowserContext());
  }
  totp::BrowseokayTotpService::GetInstance()->FillCodeForAgent(
      profile, contents->GetWeakPtr(), account_hint.value_or(std::string()),
      base::BindOnce(
          [](ValueCallback cb, totp::AgentFillResult res) {
            base::DictValue dict;
            dict.Set("ok", res.ok);
            dict.Set("filled", res.filled);
            if (!res.issuer.empty()) {
              dict.Set("issuer", res.issuer);
            }
            if (!res.account.empty()) {
              dict.Set("account", res.account);
            }
            if (!res.domain.empty()) {
              dict.Set("domain", res.domain);
            }
            if (!res.input_kind.empty()) {
              dict.Set("inputKind", res.input_kind);
            }
            if (!res.error.empty()) {
              dict.Set("error", res.error);
            }
            std::move(cb).Run(base::Value(std::move(dict)));
          },
          std::move(callback)));
}

void SpaceService::GetTotpCodeForAgent(std::optional<int> selected_space_id,
                                       std::optional<std::string> account_hint,
                                       ValueCallback callback) {
  base::Value error;
  Space* space = RequireSelectedSpace(selected_space_id, &error);
  if (!space) {
    std::move(callback).Run(std::move(error));
    return;
  }
  if (!EnsureAgentControl(*space, &error)) {
    std::move(callback).Run(std::move(error));
    return;
  }

  space->UpdateAgentKeepAlive();
  content::WebContents* contents = space->ActiveWebContents();
  if (!contents || !contents->GetPrimaryMainFrame() ||
      !contents->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    std::move(callback).Run(ErrorResult(
        contents ? "Active web contents frame unavailable"
                 : "No active web contents",
        ego_errors::kWebContentsUnavailable));
    return;
  }

  Profile* profile = ProfileForSpace(*space);
  if (!profile) {
    profile = Profile::FromBrowserContext(contents->GetBrowserContext());
  }
  totp::BrowseokayTotpService::GetInstance()->GetCodeForAgent(
      profile, contents->GetWeakPtr(), account_hint.value_or(std::string()),
      base::BindOnce(
          [](ValueCallback cb, totp::AgentCodeResult res) {
            base::DictValue dict;
            dict.Set("ok", res.ok);
            if (!res.code.empty()) {
              dict.Set("code", res.code);
            }
            if (res.ok) {
              dict.Set("remainingSeconds", res.remaining_seconds);
            }
            if (!res.issuer.empty()) {
              dict.Set("issuer", res.issuer);
            }
            if (!res.account.empty()) {
              dict.Set("account", res.account);
            }
            if (!res.domain.empty()) {
              dict.Set("domain", res.domain);
            }
            if (!res.error.empty()) {
              dict.Set("error", res.error);
            }
            std::move(cb).Run(base::Value(std::move(dict)));
          },
          std::move(callback)));
}

}  // namespace browseokay
