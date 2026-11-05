// Copyright 2026 Okayok AI
// Space chrome overlay: ego floating control pill, blue space edge, mouse ring.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_

#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_targeter_delegate.h"

namespace views {
class Label;
class LabelButton;
}  // namespace views

namespace browseokay {

class Space;
class TaskStatusRingView;

// Child of the browser contents region. The root is a pass-through except
// for the bottom control pill. Ego draws that pill over the page, not as a
// full-width top bar.
class SpaceOverlayView : public views::View,
                         public views::ViewObserver,
                         public views::ViewTargeterDelegate {
  METADATA_HEADER(SpaceOverlayView, views::View)

 public:
  explicit SpaceOverlayView(int space_id);
  ~SpaceOverlayView() override;

  SpaceOverlayView(const SpaceOverlayView&) = delete;
  SpaceOverlayView& operator=(const SpaceOverlayView&) = delete;

  int space_id() const { return space_id_; }

  void RefreshFromSpace(const Space& space);
  void ShowMouseHighlight(double x, double y);
  // Gesture draws its own marker. When the sprite pref is on, that marker
  // moves with the gesture. The orange mouse ring stays independent.
  void ShowAgentGesture(const std::string& label,
                        std::optional<double> x,
                        std::optional<double> y);

  // views::View:
  void Layout(PassKey) override;
  void ViewHierarchyChanged(
      const views::ViewHierarchyChangedDetails& details) override;

  // views::ViewObserver: keep the overlay sized to the contents container.
  void OnViewBoundsChanged(views::View* observed_view) override;
  void OnViewIsDeleting(views::View* observed_view) override;

  // views::ViewTargeterDelegate: only the pill takes clicks.
  bool DoesIntersectRect(const views::View* target,
                         const gfx::Rect& rect) const override;

 private:
  void OnTakeOverPressed();
  void OnStopPressed();
  void HideMouseHighlight();
  void SyncBoundsToParent();
  void UpdatePillChrome();

  int space_id_ = 0;
  base::ScopedObservation<views::View, views::ViewObserver> parent_observation_{
      this};
  raw_ptr<views::View> border_ = nullptr;
  raw_ptr<views::View> pill_ = nullptr;
  raw_ptr<views::Label> title_label_ = nullptr;
  raw_ptr<views::Label> status_label_ = nullptr;
  raw_ptr<views::Label> task_state_ = nullptr;
  raw_ptr<views::LabelButton> takeover_button_ = nullptr;
  raw_ptr<views::LabelButton> stop_button_ = nullptr;
  raw_ptr<TaskStatusRingView> status_ring_ = nullptr;
  raw_ptr<views::View> task_icon_ = nullptr;
  raw_ptr<views::View> mouse_ring_ = nullptr;
  raw_ptr<views::View> sprite_ = nullptr;
  raw_ptr<views::Label> gesture_label_ = nullptr;
  bool show_border_ = false;
  base::OneShotTimer mouse_hide_timer_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_
