// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_overlay_view.h"

#include <algorithm>
#include <string>

#include "base/strings/utf_string_conversions.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/ego_task_icons.h"
#include "chrome/browser/browseokay/ui/task_status_ring_view.h"
#include "chrome/grit/generated_resources.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view_targeter.h"

namespace browseokay {
namespace {

// Sampled from ego lite's floating control pill (legacy-ego-controller crop).
constexpr SkColor kPillFill = SkColorSetRGB(0x3C, 0x3E, 0x40);
constexpr SkColor kStatusBlue = SkColorSetRGB(0x8A, 0xB4, 0xF8);
// hn-bottom's Take over plate is a gray step above the pill, not a light
// chip. Pill center in that JPEG is (70,71,69); the plate away from the
// glyphs is (100,100,98), about +30. The live capture darkens this plate
// a few levels more than the pill, so the authored color sits a step
// above the +30 shift onto kPillFill.
constexpr SkColor kTakeOverFill = SkColorSetRGB(0x5E, 0x5F, 0x61);
constexpr SkColor kTakeOverText = SK_ColorWHITE;
// Stop is the pak word in the error red, not a filled capsule. hn-bottom.png
// keeps pill gray (#696A67 in that JPEG) through the whole control; the only
// red pixels are the glyphs. #F28B82 is the same palette entry ego stores at
// 0xd73f4cc next to the status blue #8AB4F8 and green #81C995.
constexpr SkColor kStopText = SkColorSetRGB(0xF2, 0x8B, 0x82);
constexpr SkColor kTaskStateText = SkColorSetRGB(0xE8, 0xEA, 0xED);

constexpr int kPillBottomMargin = 18;
constexpr int kPillSideMargin = 24;
// Take over's background helper is called with radius 12 (fmov s0, #12
// at 0x4492a68). The plate in hn-bottom runs about y364..y444, 81 px at
// 2x. Equal 13 dip insets painted 83 px; dropping one bottom dip left 82.
// The plate is then painted one physical pixel short of the button.
// Horizontal inset stays 10, matching the empty border at 0x4492898.
// The Chinese label is not padded out to the English "Take over" width.
constexpr int kButtonCornerRadius = 12;
constexpr int kTakeOverInsetH = 10;
constexpr int kTakeOverInsetTop = 13;
constexpr int kTakeOverInsetBottom = 12;
// The same crop's left edge matches a 48 px quarter-circle (24 dip). Its
// two-line pill is y331..475, 145 px. Vertical insets and the title size
// below are what make a two-line pill land on that height; a third line
// only adds its own label.
constexpr int kPillCornerRadius = 24;
// Title cap in that crop is ~24 px (12 dip). Default UI is 13 px; +4 reaches
// a cap near 12 dip. The status line stays the default size (~22 px ink).
constexpr int kTitleSizeDelta = 4;
// The bar paint site passes 28 dip, but hn-bottom's sparkle at the same
// luminance threshold is 44 px and a 28 dip slot renders 38 px. 32 dip
// scales that ink onto the crop.
constexpr int kIconDip = 32;
// Pause bars sit in their own 20 dip slot left of the sparkle. The slot
// matches a 20-canvas pause glyph so the empty padding on its right,
// plus the row gap, lands on the gap in hn-bottom.
constexpr int kPauseSlotDip = 20;

// Straight left edge of ego-lite-hn-space-live.webp (y=280..700). The wash
// runs x16..x46, 2px per stop, and the page itself starts at x48. Pak has
// no gradient stops; these are the sampled pixels.
constexpr SkColor kPageEdgeStops[] = {
    SkColorSetRGB(0xA2, 0xBD, 0xE9), SkColorSetRGB(0xA2, 0xC2, 0xF9),
    SkColorSetRGB(0xAC, 0xC8, 0xFC), SkColorSetRGB(0xB2, 0xCA, 0xFB),
    SkColorSetRGB(0xB7, 0xCD, 0xFC), SkColorSetRGB(0xBC, 0xD2, 0xFD),
    SkColorSetRGB(0xC0, 0xD8, 0xFD), SkColorSetRGB(0xC7, 0xDC, 0xFE),
    SkColorSetRGB(0xCD, 0xDF, 0xFE), SkColorSetRGB(0xD3, 0xE1, 0xFC),
    SkColorSetRGB(0xDA, 0xE6, 0xFE), SkColorSetRGB(0xDE, 0xE9, 0xFC),
    SkColorSetRGB(0xE6, 0xEE, 0xFE), SkColorSetRGB(0xEB, 0xF2, 0xFF),
    SkColorSetRGB(0xF0, 0xF3, 0xFF), SkColorSetRGB(0xF8, 0xF8, 0xFF),
};
constexpr float kPageEdgeBandDip = 2.f;
constexpr float kPageEdgeRadius = 18.f;

// ego kAgentTaskBarIcon reads as a white four-point sparkle on the pill.
class AgentTaskIconView : public views::View {
  METADATA_HEADER(AgentTaskIconView, views::View)

 public:
  AgentTaskIconView() {
    SetPreferredSize(gfx::Size(kIconDip, kIconDip));
    SetCanProcessEventsWithinSubtree(false);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    // Color id 1700 is the SkColor literal 0xFFFFFFFF. Mixer key 0x39e3e5c
    // stores it through the SkColor thunk at 0x26261e0 (ldr w0,[x0,#0x24]; ret).
    gfx::PaintVectorIcon(canvas, EgoAgentTaskBarIcon(), kIconDip, SK_ColorWHITE);
  }
};

BEGIN_METADATA(AgentTaskIconView)
END_METADATA

// Two vertical bars to the left of the sparkle in hn-bottom.png. They are
// not part of kAgentTaskBarIcon. Bright cores are about 4 px wide and 24 px
// tall at 2x, with about 6 px between them, so on the 20 dip slot that is
// a 2 by 12 dip bar and a 3 dip gap. The right edge sits at 14.5, which is
// where a 20-canvas pause glyph ends, and that is the gap to the sparkle.
class PauseBarsView : public views::View {
  METADATA_HEADER(PauseBarsView, views::View)

 public:
  PauseBarsView() {
    SetPreferredSize(gfx::Size(kPauseSlotDip, kPauseSlotDip));
    SetCanProcessEventsWithinSubtree(false);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const float scale = static_cast<float>(width()) / 20.f;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    // Same white as the sparkle. The JPEG cores land near (116,117,114)
    // because a 2 dip bar never fills a pixel the way the sparkle does.
    flags.setColor(SK_ColorWHITE);
    DrawBar(canvas, flags, scale, 7.5f);
    DrawBar(canvas, flags, scale, 12.5f);
  }

 private:
  static void DrawBar(gfx::Canvas* canvas,
                      const cc::PaintFlags& flags,
                      float scale,
                      float x) {
    constexpr float kBarWidth = 2.f;
    constexpr float kBarHeight = 12.f;
    constexpr float kBarTop = 4.f;
    canvas->DrawRoundRect(
        gfx::RectF(x * scale, kBarTop * scale, kBarWidth * scale,
                   kBarHeight * scale),
        (kBarWidth * scale) / 2.f, flags);
  }
};

BEGIN_METADATA(PauseBarsView)
END_METADATA

// The two-line row at 14/15 dip insets measures 144 px. hn-bottom's band is
// 145. Views layout is integer DIP, so the plate is painted one physical
// pixel shorter than the view and the extra dip of the view is empty.
// color() stays opaque so Label's subpixel DCHECK accepts the pill layer.
class PillBackground : public views::Background {
 public:
  PillBackground() { set_color(kPillFill); }

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const float scale = std::max(canvas->image_scale(), 1.f);
    const float painted_height =
        static_cast<float>(view->height()) - (1.f / scale);
    if (painted_height <= 0.f || view->width() <= 0) {
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kFill_Style);
    flags.setColor(kPillFill);
    canvas->DrawRoundRect(
        gfx::RectF(0.f, 0.f, static_cast<float>(view->width()), painted_height),
        static_cast<float>(kPillCornerRadius), flags);
  }
};

// 13/12 dip insets measured 82 px. hn-bottom's plate is 81. The rounded
// rect stops one physical pixel above the button's bottom edge.
class TakeOverPlateBackground : public views::Background {
 public:
  explicit TakeOverPlateBackground(SkColor color) { set_color(color); }

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const float scale = std::max(canvas->image_scale(), 1.f);
    const float painted_height =
        static_cast<float>(view->height()) - (1.f / scale);
    if (painted_height <= 0.f || view->width() <= 0) {
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kFill_Style);
    flags.setColor(color().ResolveToSkColor(view->GetColorProvider()));
    canvas->DrawRoundRect(
        gfx::RectF(0.f, 0.f, static_cast<float>(view->width()), painted_height),
        static_cast<float>(kButtonCornerRadius), flags);
  }
};

// Soft blue edge around the page while the agent is actually driving.
class SpaceEdgeView : public views::View {
  METADATA_HEADER(SpaceEdgeView, views::View)

 public:
  SpaceEdgeView() {
    SetCanProcessEventsWithinSubtree(false);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    // Sixteen 2 dip bands. A single stroke cannot follow the sampled ramp.
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(kPageEdgeBandDip);
    const gfx::RectF bounds(GetLocalBounds());
    size_t band = 0;
    for (const SkColor color : kPageEdgeStops) {
      const float inset =
          kPageEdgeBandDip * (0.5f + static_cast<float>(band));
      ++band;
      gfx::RectF rect = bounds;
      rect.Inset(inset);
      if (rect.width() <= 0.f || rect.height() <= 0.f) {
        break;
      }
      const float radius = std::max(0.f, kPageEdgeRadius - inset);
      flags.setColor(color);
      canvas->DrawRoundRect(rect, radius, flags);
    }
  }
};

BEGIN_METADATA(SpaceEdgeView)
END_METADATA

views::Label* MakePillLabel(views::View* parent, SkColor color, bool medium) {
  auto* label = parent->AddChildView(std::make_unique<views::Label>(u""));
  label->SetEnabledColor(color);
  label->SetAutoColorReadabilityEnabled(false);
  label->SetSkipSubpixelRenderingOpacityCheck(true);
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label->SetElideBehavior(gfx::ELIDE_TAIL);
  // Title is the heavier white line in ego's pill; the status line stays
  // the default UI size.
  gfx::FontList font =
      gfx::FontList().DeriveWithSizeDelta(medium ? kTitleSizeDelta : 0);
  if (medium) {
    font = font.DeriveWithWeight(gfx::Font::Weight::SEMIBOLD);
  }
  label->SetFontList(font);
  return label;
}

void StylePillButton(views::LabelButton* button, SkColor fill, SkColor text) {
  button->SetEnabledTextColors(text);
  // An inactive window paints STATE_DISABLED and would gray the label out.
  button->SetTextColor(views::Button::STATE_DISABLED, text);
  button->SetBackground(std::make_unique<TakeOverPlateBackground>(fill));
  // Horizontal 10 matches ego's empty border. Top 13 and bottom 12, then
  // one unpainted physical pixel, are what the 82 px plate was short.
  button->SetBorder(views::CreateEmptyBorder(gfx::Insets::TLBR(
      kTakeOverInsetTop, kTakeOverInsetH, kTakeOverInsetBottom,
      kTakeOverInsetH)));
  button->SetHorizontalAlignment(gfx::ALIGN_CENTER);
}

// Ego's Stop sits on the pill fill. No second rounded rect; the word stays
// on the text line.
void StyleStopLabel(views::LabelButton* button) {
  button->SetEnabledTextColors(kStopText);
  // An inactive window paints STATE_DISABLED. The enabled-only setter would
  // leave the theme gray, which disappears on the pill.
  button->SetTextColor(views::Button::STATE_DISABLED, kStopText);
  button->SetBackground(nullptr);
  button->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(0, 8)));
  button->SetHorizontalAlignment(gfx::ALIGN_CENTER);
}

// Blue line on the pill. Running keeps ego's "Agent is in control" sentence.
// Done / Failed switch to those pak strings. setAgentTaskState is a third line.
std::u16string StatusLineFor(const Space& space) {
  switch (space.task_status()) {
    case TaskStatus::kDone:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_DONE);
    case TaskStatus::kFailed:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_FAILED);
    case TaskStatus::kNeedAction:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NEED_YOUR_ACTION);
    case TaskStatus::kRunning:
    case TaskStatus::kNone:
      break;
  }
  if (space.user_in_control()) {
    const std::string& reason = space.user_in_control_reason();
    if (reason.empty() || reason == "manual_takeover") {
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_USER_IN_CONTROL);
    }
    return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NEED_YOUR_ACTION);
  }
  return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_IN_CONTROL);
}

SkColor StatusColorFor(const Space& space) {
  if (space.task_status() == TaskStatus::kFailed) {
    return SkColorSetRGB(0xF2, 0x8B, 0x82);
  }
  if (space.task_status() == TaskStatus::kDone) {
    return SkColorSetRGB(0x81, 0xC9, 0x95);
  }
  return kStatusBlue;
}

TaskRingPhase RingPhaseFor(const Space& space) {
  if (space.task_status() == TaskStatus::kDone) {
    return TaskRingPhase::kDone;
  }
  if (space.task_status() == TaskStatus::kFailed) {
    return TaskRingPhase::kFailed;
  }
  if (space.ownership() == "agent" && !space.user_in_control() &&
      space.task_status() == TaskStatus::kRunning) {
    return TaskRingPhase::kSpin;
  }
  return TaskRingPhase::kHold;
}

bool PillVisibleFor(const Space& space) {
  return space.ownership() == "agent" || space.user_in_control() ||
         space.task_status() == TaskStatus::kDone ||
         space.task_status() == TaskStatus::kFailed ||
         !space.agent_task_state().empty();
}

}  // namespace

SpaceOverlayView::SpaceOverlayView(int space_id) : space_id_(space_id) {
  SetCanProcessEventsWithinSubtree(true);
  // Clicks outside the pill fall through to the page.
  SetEventTargeter(std::make_unique<views::ViewTargeter>(this));

  border_ = AddChildView(std::make_unique<SpaceEdgeView>());
  border_->SetVisible(false);

  pill_ = AddChildView(std::make_unique<views::View>());
  pill_->SetPaintToLayer();
  pill_->layer()->SetFillsBoundsOpaquely(false);
  pill_->SetBackground(std::make_unique<PillBackground>());
  // hn-bottom's two-line pill is y331..475, 145 px. 14/15 dip insets
  // measured 144. PillBackground paints one physical pixel less than the
  // view, and Layout adds the dip that holds that pixel.
  auto* row = pill_->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal,
      gfx::Insets::TLBR(14, 12, 15, 12), 8));
  row->set_cross_axis_alignment(views::BoxLayout::CrossAxisAlignment::kCenter);

  pill_->AddChildView(std::make_unique<PauseBarsView>());
  task_icon_ = pill_->AddChildView(std::make_unique<AgentTaskIconView>());
  status_ring_ = pill_->AddChildView(std::make_unique<TaskStatusRingView>());

  auto* text = pill_->AddChildView(std::make_unique<views::View>());
  auto* text_col = text->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(), 2));
  title_label_ = MakePillLabel(text, SK_ColorWHITE, true);
  status_label_ = MakePillLabel(text, kStatusBlue, false);
  task_state_ = MakePillLabel(text, kTaskStateText, false);
  text_col->SetFlexForView(title_label_, 1);
  row->SetFlexForView(text, 1);

  takeover_button_ = pill_->AddChildView(std::make_unique<views::LabelButton>(
      base::BindRepeating(&SpaceOverlayView::OnTakeOverPressed,
                          base::Unretained(this)),
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_TAKE_OVER)));
  StylePillButton(takeover_button_, kTakeOverFill, kTakeOverText);

  stop_button_ = pill_->AddChildView(std::make_unique<views::LabelButton>(
      base::BindRepeating(&SpaceOverlayView::OnStopPressed,
                          base::Unretained(this)),
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_STOP)));
  StyleStopLabel(stop_button_);

  mouse_ring_ = AddChildView(std::make_unique<views::View>());
  mouse_ring_->SetPaintToLayer();
  mouse_ring_->layer()->SetFillsBoundsOpaquely(false);
  mouse_ring_->SetBackground(views::CreateRoundedRectBackground(
      SkColorSetARGB(0x59, 0xFF, 0x6A, 0x00), 14));
  mouse_ring_->SetBorder(views::CreateRoundedRectBorder(
      2, 14, SkColorSetRGB(0xFF, 0x6A, 0x00)));
  mouse_ring_->SetVisible(false);
  mouse_ring_->SetCanProcessEventsWithinSubtree(false);

  sprite_ = AddChildView(std::make_unique<views::View>());
  sprite_->SetPaintToLayer();
  sprite_->layer()->SetFillsBoundsOpaquely(false);
  sprite_->SetBackground(views::CreateRoundedRectBackground(
      SkColorSetRGB(0xFF, 0x6A, 0x00), 8));
  sprite_->SetVisible(false);
  sprite_->SetCanProcessEventsWithinSubtree(false);
  sprite_->SetBounds(12, 12, 16, 16);

  gesture_label_ = AddChildView(std::make_unique<views::Label>(u""));
  gesture_label_->SetEnabledColor(SK_ColorWHITE);
  gesture_label_->SetBackgroundColor(SkColorSetARGB(0xCC, 0x1C, 0x1D, 0x1F));
  gesture_label_->SetVisible(false);
  gesture_label_->SetCanProcessEventsWithinSubtree(false);
}

SpaceOverlayView::~SpaceOverlayView() = default;

void SpaceOverlayView::RefreshFromSpace(const Space& space) {
  if (title_label_) {
    const std::u16string name = space.name().empty()
                                    ? l10n_util::GetStringUTF16(
                                          IDS_BROWSEOKAY_AGENT_TASK)
                                    : base::UTF8ToUTF16(space.name());
    title_label_->SetText(name);
  }
  if (status_label_) {
    status_label_->SetText(StatusLineFor(space));
    status_label_->SetEnabledColor(StatusColorFor(space));
  }
  if (task_state_) {
    const bool has_state = !space.agent_task_state().empty();
    task_state_->SetVisible(has_state);
    if (has_state) {
      task_state_->SetText(base::UTF8ToUTF16(space.agent_task_state()));
    }
  }
  if (status_ring_) {
    status_ring_->SetPhase(RingPhaseFor(space));
  }
  if (takeover_button_) {
    const bool ended = space.task_status() == TaskStatus::kDone ||
                       space.task_status() == TaskStatus::kFailed;
    const bool give_back = space.user_in_control();
    takeover_button_->SetVisible(!ended && space.IsAssignedToAgent());
    takeover_button_->SetText(l10n_util::GetStringUTF16(
        give_back ? IDS_BROWSEOKAY_RETURN_TO_AGENT
                  : IDS_BROWSEOKAY_TAKE_OVER));
  }
  if (stop_button_) {
    const bool ended = space.task_status() == TaskStatus::kDone ||
                       space.task_status() == TaskStatus::kFailed;
    stop_button_->SetVisible(!ended && space.IsAssignedToAgent());
  }
  // Glass frame: ego's orange content border while the agent drives the Space.
  show_border_ = GlassFrameEnabled() && space.ownership() == "agent" &&
                 !space.user_in_control() &&
                 space.task_status() == TaskStatus::kRunning;
  if (border_) {
    border_->SetVisible(show_border_);
  }
  if (pill_) {
    pill_->SetVisible(PillVisibleFor(space));
  }
  if (sprite_) {
    sprite_->SetVisible(AgentSpriteEnabled());
  }
  InvalidateLayout();
}

void SpaceOverlayView::ShowAgentGesture(const std::string& label,
                                        std::optional<double> x,
                                        std::optional<double> y) {
  // ego 0.6.2.7 把 gesture 接到 agent sprite 上，但二进制里没有可还原的
  // 时间线。这里由 gesture 自己给出可见反馈；sprite 开关只控制那个小标记。
  if (x.has_value() && y.has_value()) {
    ShowMouseHighlight(*x, *y);
  }
  if (gesture_label_) {
    gesture_label_->SetText(base::UTF8ToUTF16(label));
    gesture_label_->SetVisible(true);
    const int left = x.has_value() ? static_cast<int>(*x) + 18 : 24;
    const int top = y.has_value() ? static_cast<int>(*y) + 18 : 24;
    gesture_label_->SetBounds(left, top, 160, 22);
  }
  if (sprite_ && AgentSpriteEnabled()) {
    sprite_->SetVisible(true);
    if (x.has_value() && y.has_value()) {
      sprite_->SetBounds(static_cast<int>(*x) - 8, static_cast<int>(*y) - 24,
                         16, 16);
    }
  }
}

void SpaceOverlayView::ShowMouseHighlight(double x, double y) {
  if (!mouse_ring_) {
    return;
  }
  constexpr int kMouseRingSize = 28;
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

void SpaceOverlayView::UpdatePillChrome() {
  if (!pill_) {
    return;
  }
  const float radius = static_cast<float>(kPillCornerRadius);
  pill_->SetBackground(std::make_unique<PillBackground>());
  if (pill_->layer()) {
    pill_->layer()->SetRoundedCornerRadius(gfx::RoundedCornersF(radius));
  }
}

void SpaceOverlayView::Layout(PassKey) {
  const gfx::Rect bounds = GetLocalBounds();
  if (border_) {
    border_->SetBoundsRect(bounds);
  }
  if (pill_ && pill_->GetVisible()) {
    const gfx::Size preferred = pill_->GetPreferredSize();
    const int max_width = std::max(120, bounds.width() - kPillSideMargin * 2);
    const int width = std::min(preferred.width(), max_width);
    // +1 dip is the slot for the physical pixel PillBackground leaves
    // unpainted, so a 144 px row becomes 145.
    const int height = std::max(preferred.height(), 48) + 1;
    const int x = bounds.x() + (bounds.width() - width) / 2;
    const int y = bounds.bottom() - height - kPillBottomMargin;
    UpdatePillChrome();
    pill_->SetBounds(x, y, width, height);
  }
}

bool SpaceOverlayView::DoesIntersectRect(const views::View* target,
                                         const gfx::Rect& rect) const {
  DCHECK_EQ(target, this);
  if (!GetVisible() || !pill_ || !pill_->GetVisible()) {
    return false;
  }
  return pill_->bounds().Intersects(rect);
}

void SpaceOverlayView::OnTakeOverPressed() {
  SpaceService::GetInstance()->HandleOverlayTakeOverPressed(space_id_);
}

void SpaceOverlayView::OnStopPressed() {
  SpaceService::GetInstance()->HandleOverlayStopPressed(space_id_);
}

BEGIN_METADATA(SpaceOverlayView)
END_METADATA

}  // namespace browseokay
