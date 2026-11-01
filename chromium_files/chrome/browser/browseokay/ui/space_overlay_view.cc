// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_overlay_view.h"

#include <string>

#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "ui/base/metadata/metadata_impl_macros.h"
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
constexpr int kMouseRingSize = 28;

std::u16string StatusTextFor(const Space& space) {
  if (space.user_in_control()) {
    const std::string& reason = space.user_in_control_reason();
    if (!reason.empty()) {
      return base::UTF8ToUTF16("User control: " + reason);
    }
    return u"User control";
  }
  if (!space.agent_task_state().empty()) {
    return base::UTF8ToUTF16(space.agent_task_state());
  }
  if (space.ownership() == "agent") {
    return u"Agent working";
  }
  return u"Space";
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
  auto* bar_layout =
      control_bar_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(4, 10),
          8));
  bar_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  status_label_ =
      control_bar_->AddChildView(std::make_unique<views::Label>(u""));
  status_label_->SetEnabledColor(SK_ColorWHITE);
  status_label_->SetAutoColorReadabilityEnabled(false);
  status_label_->SetSkipSubpixelRenderingOpacityCheck(true);
  status_label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  bar_layout->SetFlexForView(status_label_, 1);

  takeover_button_ = control_bar_->AddChildView(
      std::make_unique<views::LabelButton>(
          base::BindRepeating(&SpaceOverlayView::OnTakeOverPressed,
                              base::Unretained(this)),
          u"Take over"));
  takeover_button_->SetEnabledTextColors(SK_ColorWHITE);
  takeover_button_->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(2, 8)));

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
  if (takeover_button_) {
    if (space.user_in_control()) {
      takeover_button_->SetText(u"Give back");
    } else if (space.ownership() == "agent") {
      takeover_button_->SetText(u"Take over");
    } else {
      takeover_button_->SetText(u"Claim");
    }
    // Hide bar chrome when Space is a plain user window with no agent state.
    const bool show_bar =
        space.ownership() == "agent" || space.user_in_control() ||
        !space.agent_task_state().empty();
    if (control_bar_) {
      control_bar_->SetVisible(show_bar);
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

void SpaceOverlayView::Layout(PassKey) {
  const gfx::Rect bounds = GetLocalBounds();
  if (control_bar_ && control_bar_->GetVisible()) {
    control_bar_->SetBounds(0, 0, bounds.width(), kControlBarHeight);
  }
  // mouse_ring_ keeps absolute bounds set in ShowMouseHighlight.
}

void SpaceOverlayView::OnTakeOverPressed() {
  SpaceService::GetInstance()->HandleOverlayTakeOverPressed(space_id_);
}

BEGIN_METADATA(SpaceOverlayView)
END_METADATA

}  // namespace browseokay
