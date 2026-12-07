// Copyright 2026 Okayok AI
// Space chrome overlay: single unified full-window Agent overlay hosted at the
// topmost layer of BrowserView (seamless dot-matrix + orbiting blue aura +
// full-window input lock + cursor spotlight + floating control pill) and
// full-window Spaces Manager WebUI host.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "components/prefs/pref_change_registrar.h"
#include "third_party/skia/include/core/SkRegion.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/native_ui_types.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_targeter_delegate.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}

namespace views {
class Label;
class LabelButton;
class WebView;
}  // namespace views

namespace browseokay {

class Space;
class TaskStatusRingView;

// 网格打开时，|screen_point| 是否该拖动窗口。
// true：顶栏空白；false：交给 WebUI（清理按钮等）；nullopt：网格未开或不是顶栏。
std::optional<bool> SpacesHeaderDragDecision(BrowserWindowInterface* browser,
                                             const gfx::Point& screen_point);

// Lightweight anchor mounted in BrowserView's contents container. It mounts
// TWO topmost full-window layers directly onto BrowserView (GetContentsView()):
//  1. |agent_stage_| — single unbroken full-window Agent overlay covering
//     tabstrip + toolbar + bookmarks + webpage seamlessly (with a top-right
//     cutout for the global Spaces badge button).
//  2. |spaces_view_| — full-window Spaces Manager WebUI above |agent_stage_|.
class SpaceOverlayView : public views::View,
                         public views::ViewObserver {
  METADATA_HEADER(SpaceOverlayView, views::View)

 public:
  SpaceOverlayView(int space_id, BrowserWindowInterface* browser);
  ~SpaceOverlayView() override;

  SpaceOverlayView(const SpaceOverlayView&) = delete;
  SpaceOverlayView& operator=(const SpaceOverlayView&) = delete;

  int space_id() const { return space_id_; }
  void SetSpaceId(int space_id) { space_id_ = space_id; }

  void RefreshFromSpace(const Space& space);
  void ShowSpacesManager();
  void HideSpacesManager(bool animate = true);
  bool spaces_manager_visible() const { return show_spaces_manager_; }
  void FocusSpacesWebContents();
  void NotifyOverviewShown();
  void DispatchOverviewCommand(const std::string& command, int arg);

  // 顶栏 app-region 命中。仅在网格可见且页面已上报区域时给出结果。
  std::optional<bool> HeaderDragAtScreenPoint(
      const gfx::Point& screen_point) const;
  void SetHeaderDragRegion(SkRegion region);

  void ShowMouseHighlight(double x, double y, const std::string& label = "");
  void ShowAgentGesture(const std::string& type,
                        const std::string& label,
                        std::optional<double> x,
                        std::optional<double> y);

  // views::View:
  void ViewHierarchyChanged(
      const views::ViewHierarchyChangedDetails& details) override;

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override;
  void OnViewIsDeleting(views::View* observed_view) override;

 private:
  class AgentControlScrimView;
  class AgentCursorView;
  class FullWindowAgentStage;
  class SpinningStarView;

  void EnsureAgentStageAttached();
  void OnTakeOverPressed();
  void OnStopPressed();
  void TriggerLockNudge();
  void SyncKeyboardLock();
  void OnVisualPrefChanged();
  void SyncBoundsToParent();
  void SyncFullWindowLayers();
  gfx::PointF ContentToStagePoint(double x, double y) const;
  BrowserWindowInterface* ResolveBrowser() const;

  int space_id_ = 0;
  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  base::ScopedObservation<views::View, views::ViewObserver> parent_observation_{
      this};
  base::ScopedObservation<views::View, views::ViewObserver>
      window_host_observation_{this};
  class SpacesPageDelegate;

  raw_ptr<views::View> window_host_ = nullptr;
  raw_ptr<FullWindowAgentStage> agent_stage_ = nullptr;
  // 先于 |spaces_contents_| 声明，析构时页面先销毁、委托后销毁。
  std::unique_ptr<SpacesPageDelegate> spaces_page_delegate_;
  std::unique_ptr<content::WebContents> spaces_contents_;
  bool header_drag_region_set_ = false;
  SkRegion header_drag_region_;
  raw_ptr<views::WebView> spaces_view_ = nullptr;
  raw_ptr<views::View> global_spaces_button_ = nullptr;
  bool show_spaces_manager_ = false;
  uint64_t spaces_anim_gen_ = 0;
  gfx::NativeWindow locked_window_{};
  PrefChangeRegistrar pref_registrar_;
  base::WeakPtrFactory<SpaceOverlayView> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_
