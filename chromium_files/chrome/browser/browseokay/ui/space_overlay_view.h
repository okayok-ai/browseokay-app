// Copyright 2026 Okayok AI
// Space chrome overlay: status + takeover + mouse highlight (design §5.6).

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"

namespace views {
class Label;
class LabelButton;
}  // namespace views

namespace browseokay {

class TaskStatusRingView;

class Space;

// Child of the browser contents region for agent-owned Space windows.
class SpaceOverlayView : public views::View, public views::ViewObserver {
  METADATA_HEADER(SpaceOverlayView, views::View)

 public:
  explicit SpaceOverlayView(int space_id);
  ~SpaceOverlayView() override;

  SpaceOverlayView(const SpaceOverlayView&) = delete;
  SpaceOverlayView& operator=(const SpaceOverlayView&) = delete;

  int space_id() const { return space_id_; }

  void RefreshFromSpace(const Space& space);
  void ShowMouseHighlight(double x, double y);

  // views::View:
  void Layout(PassKey) override;
  void ViewHierarchyChanged(
      const views::ViewHierarchyChangedDetails& details) override;

  // views::ViewObserver: keep the bar sized to the contents container.
  // MultiContentsView does not lay out this extra child.
  void OnViewBoundsChanged(views::View* observed_view) override;
  void OnViewIsDeleting(views::View* observed_view) override;

 private:
  void OnTakeOverPressed();
  void HideMouseHighlight();
  void SyncBoundsToParent();

  int space_id_ = 0;
  base::ScopedObservation<views::View, views::ViewObserver> parent_observation_{
      this};
  raw_ptr<views::View> control_bar_ = nullptr;
  raw_ptr<views::View> control_line_ = nullptr;
  raw_ptr<views::View> task_line_ = nullptr;
  raw_ptr<views::Label> status_label_ = nullptr;
  raw_ptr<views::Label> task_title_ = nullptr;
  raw_ptr<views::Label> task_state_ = nullptr;
  raw_ptr<views::LabelButton> takeover_button_ = nullptr;
  raw_ptr<TaskStatusRingView> status_ring_ = nullptr;
  raw_ptr<views::View> mouse_ring_ = nullptr;
  base::OneShotTimer mouse_hide_timer_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_OVERLAY_VIEW_H_
