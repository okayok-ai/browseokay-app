// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_overlay_view.h"

#include <string>

#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/task_status_ring_view.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/fill_layout.h"

namespace browseokay {
namespace {

constexpr int kControlBarHeight = 36;
constexpr int kTaskRowHeight = 36;
constexpr int kMouseRingSize = 28;

// ego lite ControlBarView only. handOff (manual_takeover) is "You're in
// control" / 你正在控制. A permission or device-chooser handoff is
// "Need your action" / 需要你处理. Agent control is "Agent is in control"
// / Agent 正在控制. setAgentTaskState does not replace this sentence.
std::u16string StatusTextFor(const Space& space) {
  if (space.user_in_control()) {
    const std::string& reason = space.user_in_control_reason();
    if (reason.empty() || reason == "manual_takeover") {
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_USER_IN_CONTROL);
    }
    return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NEED_YOUR_ACTION);
  }
  return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_IN_CONTROL);
}

// ego subtitle under "Agent task". Empty setAgentTaskState falls back to
// "Browsing the web" / 正在浏览网页. The string is a second line, not the bar.
std::u16string TaskStateText(const Space& space) {
  if (!space.agent_task_state().empty()) {
    return base::UTF8ToUTF16(space.agent_task_state());
  }
  return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_BROWSING_THE_WEB);
}

views::Label* MakeBarLabel(views::View* parent, bool dim) {
  auto* label = parent->AddChildView(std::make_unique<views::Label>(u""));
  label->SetEnabledColor(dim ? SkColorSetARGB(0xCC, 0xFF, 0xFF, 0xFF)
                             : SK_ColorWHITE);
  label->SetAutoColorReadabilityEnabled(false);
  label->SetSkipSubpixelRenderingOpacityCheck(true);
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label->SetElideBehavior(gfx::ELIDE_TAIL);
  return label;
}

std::u16string TakeOverButtonText(const Space& space) {
  if (space.user_in_control()) {
    return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_RETURN_TO_AGENT);
  }
  return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_TAKE_OVER);
}

}  // namespace

SpaceOverlayView::SpaceOverlayView(int space_id) : space_id_(space_id) {
  SetCanProcessEventsWithinSubtree(true);
  // No PaintToLayer on this root: Labels DCHECK when parent layer is
  // non-opaque (ui/views/controls/label.cc).

  control_bar_ = AddChildView(std::make_unique<views::View>());
  // Fully opaque. A translucent bar lets Label's subpixel DCHECK walk up to
  // a non-opaque layer and fatal during BrowserView paint (activate / popup).
  control_bar_->SetBackground(
      views::CreateSolidBackground(SkColorSetARGB(0xFF, 0x1A, 0x1A, 0x1A)));
  // Layer so the bar composites above the web contents. The root stays
  // unlayered; a translucent ancestor layer trips Label's subpixel DCHECK.
  control_bar_->SetPaintToLayer();
  control_bar_->layer()->SetFillsBoundsOpaquely(true);
  auto* bar_column =
      control_bar_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical));
  bar_column->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  // Row 1: takeover sentence + button. Never the setAgentTaskState string.
  control_line_ = control_bar_->AddChildView(std::make_unique<views::View>());
  control_line_->SetPreferredSize(gfx::Size(1, kControlBarHeight));
  auto* bar_layout =
      control_line_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(4, 10),
          8));
  bar_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  status_label_ = MakeBarLabel(control_line_, false);
  bar_layout->SetFlexForView(status_label_, 1);

  takeover_button_ = control_line_->AddChildView(
      std::make_unique<views::LabelButton>(
          base::BindRepeating(&SpaceOverlayView::OnTakeOverPressed,
                              base::Unretained(this)),
          l10n_util::GetStringUTF16(IDS_BROWSEOKAY_TAKE_OVER)));
  takeover_button_->SetEnabledTextColors(SK_ColorWHITE);
  takeover_button_->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(2, 8)));

  // Row 2: ego task cluster. Ring + "Agent task" + state / "Browsing the web".
  task_line_ = control_bar_->AddChildView(std::make_unique<views::View>());
  task_line_->SetPreferredSize(gfx::Size(1, kTaskRowHeight));
  auto* task_layout =
      task_line_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(2, 10),
          8));
  task_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);
  status_ring_ =
      task_line_->AddChildView(std::make_unique<TaskStatusRingView>());
  auto* task_text = task_line_->AddChildView(std::make_unique<views::View>());
  auto* text_column =
      task_text->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical));
  task_title_ = MakeBarLabel(task_text, true);
  task_title_->SetText(l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_TASK));
  task_state_ = MakeBarLabel(task_text, false);
  task_layout->SetFlexForView(task_text, 1);
  text_column->SetFlexForView(task_state_, 1);

  mouse_ring_ = AddChildView(std::make_unique<views::View>());
  mouse_ring_->SetBackground(views::CreateRoundedRectBackground(
      SkColorSetARGB(0x59, 0xFF, 0x6A, 0x00), kMouseRingSize / 2));
  mouse_ring_->SetBorder(views::CreateRoundedRectBorder(
      2, kMouseRingSize / 2, SkColorSetRGB(0xFF, 0x6A, 0x00)));
  mouse_ring_->SetVisible(false);
  mouse_ring_->SetCanProcessEventsWithinSubtree(false);
}

SpaceOverlayView::~SpaceOverlayView() = default;

void SpaceOverlayView::RefreshFromSpace(const Space& space) {
  if (status_label_) {
    status_label_->SetText(StatusTextFor(space));
  }
  if (task_state_) {
    task_state_->SetText(TaskStateText(space));
  }
  if (status_ring_) {
    // Spin only while the agent is working. User control holds the arc.
    status_ring_->SetSpinning(space.ownership() == "agent" &&
                              !space.user_in_control());
  }
  if (takeover_button_) {
    takeover_button_->SetText(TakeOverButtonText(space));
    // Hide bar chrome when Space is a plain user window with no agent state.
    const bool show_bar =
        space.ownership() == "agent" || space.user_in_control() ||
        !space.agent_task_state().empty();
    if (control_bar_) {
      control_bar_->SetVisible(show_bar);
    }
    if (task_line_) {
      task_line_->SetVisible(show_bar);
    }
  }
  InvalidateLayout();
}

void SpaceOverlayView::ShowMouseHighlight(double x, double y) {
  if (!mouse_ring_) {
    return;
  }
  const int left = static_cast<int>(x) - kMouseRingSize / 2;
  const int top = static_cast<int>(y) - kMouseRingSize / 2;
  mouse_ring_->SetBounds(left, top, kMouseRingSize, kMouseRingSize);
  mouse_ring_->SetVisible(true);
  mouse_hide_timer_.Start(FROM_HERE, base::Milliseconds(650), this,
                          &SpaceOverlayView::HideMouseHighlight);
}

void SpaceOverlayView::HideMouseHighlight() {
  if (mouse_ring_) {
    mouse_ring_->SetVisible(false);
  }
}

void SpaceOverlayView::ViewHierarchyChanged(
    const views::ViewHierarchyChangedDetails& details) {
  if (details.child != this) {
    return;
  }
  if (details.is_add && parent()) {
    parent_observation_.Observe(parent());
    SyncBoundsToParent();
  } else if (!details.is_add) {
    parent_observation_.Reset();
  }
}

void SpaceOverlayView::OnViewBoundsChanged(views::View* observed_view) {
  if (observed_view == parent()) {
    SyncBoundsToParent();
  }
}

void SpaceOverlayView::OnViewIsDeleting(views::View* observed_view) {
  if (observed_view == parent()) {
    parent_observation_.Reset();
  }
}

void SpaceOverlayView::SyncBoundsToParent() {
  if (!parent()) {
    return;
  }
  SetBoundsRect(parent()->GetLocalBounds());
}

void SpaceOverlayView::Layout(PassKey) {
  const gfx::Rect bounds = GetLocalBounds();
  if (control_bar_ && control_bar_->GetVisible()) {
    int height = kControlBarHeight;
    if (task_line_ && task_line_->GetVisible()) {
      height += kTaskRowHeight;
    }
    control_bar_->SetBounds(0, 0, bounds.width(), height);
  }
  // mouse_ring_ keeps absolute bounds set in ShowMouseHighlight.
}

void SpaceOverlayView::OnTakeOverPressed() {
  SpaceService::GetInstance()->HandleOverlayTakeOverPressed(space_id_);
}

BEGIN_METADATA(SpaceOverlayView)
END_METADATA

}  // namespace browseokay
