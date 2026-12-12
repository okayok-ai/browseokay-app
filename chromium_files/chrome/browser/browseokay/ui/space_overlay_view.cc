// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_overlay_view.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_filter.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_recorder.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"
#include "chrome/browser/browseokay/ui/space_overview_view.h"
#include "chrome/browser/browseokay/ui/space_window_mac.h"
#include "chrome/browser/browseokay/ui/task_status_ring_view.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "chrome/grit/generated_resources.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/web_ui.h"
#include "content/public/common/referrer.h"
#include "third_party/blink/public/mojom/page/draggable_region.mojom.h"
#include "ui/gfx/draggable_region.h"
#include "third_party/skia/include/core/SkClipOp.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/page_transition_types.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/events/event.h"
#include "ui/views/controls/webview/unhandled_keyboard_event_handler.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/text_elider.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_targeter.h"
#include "ui/views/widget/widget.h"

namespace browseokay {
namespace {

constexpr int kPillWidth = 424;
constexpr int kPillHeight = 58;
constexpr int kPillBottomMargin = 28;
constexpr int kPillSideMargin = 24;
constexpr int kPillCornerRadius = 29;
constexpr int kButtonCornerRadius = 18;
constexpr int kBadgeDip = 34;

constexpr SkColor kPillTop = SkColorSetARGB(0xF2, 0x16, 0x1A, 0x24);
constexpr SkColor kPillBottom = SkColorSetARGB(0xF7, 0x0E, 0x11, 0x1A);
constexpr SkColor kPillTitle = SkColorSetRGB(0xF8, 0xFA, 0xFC);
constexpr SkColor kStatusSky = SkColorSetRGB(0x7D, 0xD3, 0xFC);
constexpr SkColor kStatusTakeover = SkColorSetRGB(0x93, 0xC5, 0xFD);
constexpr SkColor kStatusNeedAction = SkColorSetRGB(0xFC, 0xD3, 0x4D);

constexpr SkColor kTakeOverFill = SkColorSetARGB(0x1F, 0xFF, 0xFF, 0xFF);
constexpr SkColor kTakeOverHoverFill = SkColorSetARGB(0x33, 0xFF, 0xFF, 0xFF);
constexpr SkColor kTakeOverPressFill = SkColorSetARGB(0x14, 0xFF, 0xFF, 0xFF);
constexpr SkColor kTakeOverBorder = SkColorSetARGB(0x2E, 0xFF, 0xFF, 0xFF);

constexpr SkColor kReturnFill = SkColorSetRGB(0x25, 0x63, 0xEB);
constexpr SkColor kReturnHoverFill = SkColorSetRGB(0x3B, 0x82, 0xF6);
constexpr SkColor kReturnPressFill = SkColorSetRGB(0x1D, 0x4E, 0xD8);
constexpr SkColor kReturnBorder = SkColorSetARGB(0x38, 0xFF, 0xFF, 0xFF);

constexpr SkColor kStopFill = SkColorSetARGB(0x24, 0xEF, 0x44, 0x44);
constexpr SkColor kStopHoverFill = SkColorSetARGB(0x42, 0xEF, 0x44, 0x44);
constexpr SkColor kStopPressFill = SkColorSetARGB(0x57, 0xEF, 0x44, 0x44);
constexpr SkColor kStopBorder = SkColorSetARGB(0x4D, 0xF8, 0x71, 0x71);
// Preserves the crimson signature detected by phase1-control-surface-smoke.
constexpr SkColor kStopText = SkColorSetRGB(0xFB, 0x74, 0x6A);

constexpr int kTitleSizeDelta = 1;

SkColor LerpSkColor(SkColor a, SkColor b, double t) {
  const double clamped = std::clamp(t, 0.0, 1.0);
  auto lerp = [clamped](U8CPU c1, U8CPU c2) -> U8CPU {
    return static_cast<U8CPU>(
        std::lround(static_cast<double>(c1) +
                    (static_cast<double>(c2) - static_cast<double>(c1)) *
                        clamped));
  };
  return SkColorSetARGB(lerp(SkColorGetA(a), SkColorGetA(b)),
                          lerp(SkColorGetR(a), SkColorGetR(b)),
                          lerp(SkColorGetG(a), SkColorGetG(b)),
                          lerp(SkColorGetB(a), SkColorGetB(b)));
}

// Top-right cutout for the global 28x28 circular Spaces/Task-count button
// (centered at right=24, y=21 inside the 42px tabstrip) so it remains crystal
// clear and clickable above the full-window scrim.
gfx::Rect TopRightSpacesCutout(const gfx::Rect& bounds) {
  return gfx::Rect(std::max(0, bounds.right() - 44), 0, 44, 42);
}

// Top-left cutout for macOS traffic lights so close/minimize/zoom stay usable.
gfx::Rect TopLeftTrafficLightCutout() {
  return gfx::Rect(0, 0, 78, 42);
}

sk_sp<cc::PaintShader> CreateDotMatrixShader() {
  constexpr float kTile = 7.f;
  cc::PaintRecorder recorder;
  cc::PaintCanvas* c = recorder.beginRecording();
  cc::PaintFlags dot;
  dot.setAntiAlias(true);
  dot.setStyle(cc::PaintFlags::kFill_Style);
  dot.setColor(SK_ColorWHITE);
  c->drawOval(SkRect::MakeXYWH(kTile * 0.5f - 1.15f, kTile * 0.5f - 1.15f,
                               2.3f, 2.3f),
              dot);
  return cc::PaintShader::MakePaintRecord(
      recorder.finishRecordingAsPicture(), SkRect::MakeWH(kTile, kTile),
      SkTileMode::kRepeat, SkTileMode::kRepeat, /*local_matrix=*/nullptr);
}

class PillBackground : public views::Background {
 public:
  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    if (view->width() <= 0 || view->height() <= 0) {
      return;
    }
    const gfx::RectF rect(0.f, 0.f, static_cast<float>(view->width()),
                          static_cast<float>(view->height()));
    const SkPoint points[2] = {SkPoint::Make(0.f, 0.f),
                               SkPoint::Make(0.f, rect.height())};
    const SkColor4f colors[2] = {SkColor4f::FromColor(kPillTop),
                                 SkColor4f::FromColor(kPillBottom)};
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setShader(cc::PaintShader::MakeLinearGradient(
        points, colors, /*pos=*/nullptr, 2, SkTileMode::kClamp));
    canvas->DrawRoundRect(rect, static_cast<float>(kPillCornerRadius), fill);

    gfx::RectF stroke_rect = rect;
    stroke_rect.Inset(0.5f);
    const SkColor4f rim_colors[2] = {
        SkColor4f::FromColor(SkColorSetARGB(0x38, 0xFF, 0xFF, 0xFF)),
        SkColor4f::FromColor(SkColorSetARGB(0x10, 0xFF, 0xFF, 0xFF))};
    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(1.f);
    border.setShader(cc::PaintShader::MakeLinearGradient(
        points, rim_colors, /*pos=*/nullptr, 2, SkTileMode::kClamp));
    canvas->DrawRoundRect(stroke_rect,
                          static_cast<float>(kPillCornerRadius) - 0.5f, border);
  }
};

class PillActionButton : public views::LabelButton {
  METADATA_HEADER(PillActionButton, views::LabelButton)

 public:
  PillActionButton(PressedCallback callback, const std::u16string& text)
      : views::LabelButton(std::move(callback), text) {
    SetAnimateOnStateChange(true);
    SetAnimationDuration(base::Milliseconds(190));
  }
  ~PillActionButton() override = default;

  double HoverProgress() const {
    if (GetState() == STATE_PRESSED) {
      return 1.0;
    }
    if (hover_animation().is_animating()) {
      return hover_animation().GetCurrentValue();
    }
    return (GetState() == STATE_HOVERED || IsMouseHovered()) ? 1.0 : 0.0;
  }
};

BEGIN_METADATA(PillActionButton)
END_METADATA

class PillActionBackground : public views::Background {
 public:
  PillActionBackground(SkColor normal,
                       SkColor hover,
                       SkColor pressed,
                       SkColor border)
      : normal_(normal),
        hover_(hover),
        pressed_(pressed),
        border_(border),
        hover_border_(SkColorSetARGB(
            static_cast<U8CPU>(
                std::min<int>(255, static_cast<int>(SkColorGetA(border)) + 0x2C)),
            SkColorGetR(border),
            SkColorGetG(border),
            SkColorGetB(border))) {}

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    if (view->width() <= 0 || view->height() <= 0) {
      return;
    }
    const auto* button =
        static_cast<const PillActionButton*>(views::Button::AsButton(view));
    const bool pressed =
        button && button->GetState() == views::Button::STATE_PRESSED;
    const double hover_t = button ? button->HoverProgress() : 0.0;

    const SkColor color =
        pressed ? pressed_ : LerpSkColor(normal_, hover_, hover_t);
    const SkColor rim_color =
        LerpSkColor(border_, hover_border_, pressed ? 0.5 : hover_t);

    const gfx::RectF rect(0.f, 0.f, static_cast<float>(view->width()),
                          static_cast<float>(view->height()));
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kFill_Style);
    flags.setColor(color);
    canvas->DrawRoundRect(rect, static_cast<float>(kButtonCornerRadius), flags);

    if (hover_t > 0.01 && !pressed) {
      const SkPoint points[2] = {SkPoint::Make(0.f, 0.f),
                                 SkPoint::Make(0.f, rect.height())};
      const U8CPU sheen_a = static_cast<U8CPU>(std::lround(hover_t * 32.0));
      const SkColor4f sheen_colors[2] = {
          SkColor4f::FromColor(SkColorSetARGB(sheen_a, 0xFF, 0xFF, 0xFF)),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      cc::PaintFlags sheen;
      sheen.setAntiAlias(true);
      sheen.setStyle(cc::PaintFlags::kFill_Style);
      sheen.setShader(cc::PaintShader::MakeLinearGradient(
          points, sheen_colors, /*pos=*/nullptr, 2, SkTileMode::kClamp));
      canvas->DrawRoundRect(rect, static_cast<float>(kButtonCornerRadius),
                            sheen);
    }

    gfx::RectF stroke_rect = rect;
    stroke_rect.Inset(0.5f);
    cc::PaintFlags rim;
    rim.setAntiAlias(true);
    rim.setStyle(cc::PaintFlags::kStroke_Style);
    rim.setStrokeWidth(1.f);
    rim.setColor(rim_color);
    canvas->DrawRoundRect(stroke_rect,
                          static_cast<float>(kButtonCornerRadius) - 0.5f, rim);
  }

 private:
  SkColor normal_;
  SkColor hover_;
  SkColor pressed_;
  SkColor border_;
  SkColor hover_border_;
};

views::Label* MakePillLabel(views::View* parent, SkColor color, bool bold) {
  auto* label = parent->AddChildView(std::make_unique<views::Label>(u""));
  label->SetEnabledColor(color);
  label->SetAutoColorReadabilityEnabled(false);
  label->SetSkipSubpixelRenderingOpacityCheck(true);
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label->SetElideBehavior(gfx::ELIDE_TAIL);
  gfx::FontList font =
      gfx::FontList().DeriveWithSizeDelta(bold ? kTitleSizeDelta : -1);
  font = font.DeriveWithWeight(bold ? gfx::Font::Weight::SEMIBOLD
                                    : gfx::Font::Weight::MEDIUM);
  label->SetFontList(font);
  return label;
}

void StylePillButton(views::LabelButton* button,
                     SkColor normal_fill,
                     SkColor hover_fill,
                     SkColor pressed_fill,
                     SkColor border_color,
                     SkColor text) {
  button->SetEnabledTextColors(text);
  button->SetTextColor(views::Button::STATE_HOVERED, text);
  button->SetTextColor(views::Button::STATE_PRESSED, text);
  button->SetTextColor(views::Button::STATE_DISABLED, text);
  button->SetLabelStyle(views::style::STYLE_BODY_4_MEDIUM);
  button->SetBackground(std::make_unique<PillActionBackground>(
      normal_fill, hover_fill, pressed_fill, border_color));
  button->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(8, 14)));
  button->SetHorizontalAlignment(gfx::ALIGN_CENTER);
}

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
  if (!space.temporary_agent_title().empty() &&
      !space.agent_task_state().empty()) {
    return base::UTF8ToUTF16(space.agent_task_state());
  }
  return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_IN_CONTROL);
}

bool NeedsAttentionFor(const Space& space) {
  if (space.task_status() == TaskStatus::kNeedAction) {
    return true;
  }
  if (space.user_in_control()) {
    const std::string& reason = space.user_in_control_reason();
    return !reason.empty() && reason != "manual_takeover";
  }
  return false;
}

SkColor StatusColorFor(const Space& space) {
  if (space.task_status() == TaskStatus::kFailed) {
    return kStopText;
  }
  if (space.task_status() == TaskStatus::kDone) {
    return SkColorSetRGB(0x6E, 0xE7, 0xB7);
  }
  if (NeedsAttentionFor(space)) {
    return kStatusNeedAction;
  }
  if (space.user_in_control()) {
    return kStatusTakeover;
  }
  return kStatusSky;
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
  if (space.task_status() == TaskStatus::kDone ||
      space.task_status() == TaskStatus::kFailed) {
    return false;
  }
  return space.ownership() == "agent" || space.user_in_control() ||
         !space.agent_task_state().empty();
}

std::string DefaultLabelForGesture(const std::string& type,
                                   const std::string& raw_label) {
  if (!raw_label.empty() && raw_label != type) {
    return raw_label;
  }
  if (type == "point") return "正在定位元素";
  if (type == "move") return "正在浏览网页";
  if (type == "browse") return "正在打开网页";
  if (type == "press") return "正在点击";
  if (type == "scroll") return "正在滚动页面";
  if (type == "write") return "正在输入内容";
  if (type == "key") return "正在按键";
  if (type == "think") return "正在思考…";
  if (type == "outcome") return raw_label == "failed" ? "任务已终止" : "任务已完成";
  return "正在浏览网页";
}

}  // namespace

// State-aware circular status badge on the left side of the control pill:
//  - kRunning: luminous sapphire rotating sweep ring + centered 4-point spark
//  - kNeedAction: warm amber breathing halo + centered rounded exclamation glyph
//  - kUserTakeover: calm sky-blue halo + centered minimalist user glyph
class SpaceOverlayView::SpinningStarView : public views::View {
  METADATA_HEADER(SpinningStarView, views::View)

 public:
  enum class BadgeState { kRunning, kNeedAction, kUserTakeover };

  SpinningStarView() {
    SetPreferredSize(gfx::Size(kBadgeDip, kBadgeDip));
    SetCanProcessEventsWithinSubtree(false);
  }

  ~SpinningStarView() override = default;

  void SetBadgeState(BadgeState state, bool spinning) {
    if (state_ == state && spinning_ == spinning) {
      return;
    }
    state_ = state;
    spinning_ = spinning;
    UpdateTimer();
    SchedulePaint();
  }

  void RefreshPref() {
    UpdateTimer();
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const float cx = static_cast<float>(width()) * 0.5f;
    const float cy = static_cast<float>(height()) * 0.5f;
    const bool anim_enabled = ShouldAnimate() && TaskRingSpinEnabled();
    const double t =
        anim_enabled ? (base::TimeTicks::Now() - start_).InSecondsF() : 0.0;

    if (state_ == BadgeState::kNeedAction) {
      const float pulse =
          anim_enabled
              ? static_cast<float>(0.5 + 0.5 * std::sin(t * 2.8))
              : 0.7f;
      // Soft amber disc.
      cc::PaintFlags disc;
      disc.setAntiAlias(true);
      disc.setStyle(cc::PaintFlags::kFill_Style);
      disc.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(44.f + 16.f * pulse)), 0xF5, 0x9E,
          0x0B));
      canvas->DrawCircle(gfx::PointF(cx, cy), 15.f, disc);

      // Amber ring hairline.
      cc::PaintFlags ring;
      ring.setAntiAlias(true);
      ring.setStyle(cc::PaintFlags::kStroke_Style);
      ring.setStrokeWidth(1.3f);
      ring.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(105.f + 70.f * pulse)), 0xFB, 0xBF,
          0x24));
      canvas->DrawCircle(gfx::PointF(cx, cy), 14.4f, ring);

      // Clean rounded exclamation glyph.
      cc::PaintFlags excl;
      excl.setAntiAlias(true);
      excl.setStyle(cc::PaintFlags::kStroke_Style);
      excl.setStrokeWidth(2.2f);
      excl.setStrokeCap(cc::PaintFlags::kRound_Cap);
      excl.setColor(SkColorSetRGB(0xFE, 0xF3, 0xC7));
      canvas->DrawLine(gfx::PointF(cx, cy - 5.2f), gfx::PointF(cx, cy + 1.0f),
                       excl);

      cc::PaintFlags dot;
      dot.setAntiAlias(true);
      dot.setStyle(cc::PaintFlags::kFill_Style);
      dot.setColor(SkColorSetRGB(0xFE, 0xF3, 0xC7));
      canvas->DrawCircle(gfx::PointF(cx, cy + 4.8f), 1.3f, dot);
      return;
    }

    if (state_ == BadgeState::kUserTakeover) {
      cc::PaintFlags disc;
      disc.setAntiAlias(true);
      disc.setStyle(cc::PaintFlags::kFill_Style);
      disc.setColor(SkColorSetARGB(0x2E, 0x38, 0xBD, 0xF8));
      canvas->DrawCircle(gfx::PointF(cx, cy), 15.f, disc);

      cc::PaintFlags ring;
      ring.setAntiAlias(true);
      ring.setStyle(cc::PaintFlags::kStroke_Style);
      ring.setStrokeWidth(1.25f);
      ring.setColor(SkColorSetARGB(0x6E, 0x7D, 0xD3, 0xFC));
      canvas->DrawCircle(gfx::PointF(cx, cy), 14.4f, ring);

      // Minimalist person silhouette (head + smooth shoulder arc).
      cc::PaintFlags person;
      person.setAntiAlias(true);
      person.setStyle(cc::PaintFlags::kFill_Style);
      person.setColor(SkColorSetRGB(0xE0, 0xF2, 0xFE));
      canvas->DrawCircle(gfx::PointF(cx, cy - 3.0f), 2.7f, person);

      SkPathBuilder shoulders;
      shoulders.moveTo(cx - 5.0f, cy + 5.6f);
      shoulders.quadTo(cx - 5.0f, cy + 1.2f, cx, cy + 1.2f);
      shoulders.quadTo(cx + 5.0f, cy + 1.2f, cx + 5.0f, cy + 5.6f);
      shoulders.close();
      canvas->DrawPath(shoulders.detach(), person);
      return;
    }

    // kRunning: Soft radial glass disc + hairline outer track + smooth
    // sweep-gradient comet ring + luminous breathing AI Core Orb.
    const SkPoint center = SkPoint::Make(cx, cy);
    const SkColor4f disc_colors[3] = {
        SkColor4f::FromColor(SkColorSetARGB(0x48, 0x3B, 0x82, 0xF6)),
        SkColor4f::FromColor(SkColorSetARGB(0x22, 0x1D, 0x4E, 0xD8)),
        SkColor4f::FromColor(SkColorSetARGB(0x08, 0x0F, 0x17, 0x2A)),
    };
    const SkScalar disc_pos[3] = {0.f, 0.58f, 1.f};
    cc::PaintFlags disc;
    disc.setAntiAlias(true);
    disc.setStyle(cc::PaintFlags::kFill_Style);
    disc.setShader(cc::PaintShader::MakeRadialGradient(
        center, 15.f, disc_colors, disc_pos, 3, SkTileMode::kClamp));
    canvas->DrawCircle(gfx::PointF(cx, cy), 15.f, disc);

    cc::PaintFlags track;
    track.setAntiAlias(true);
    track.setStyle(cc::PaintFlags::kStroke_Style);
    track.setStrokeWidth(1.2f);
    track.setColor(SkColorSetARGB(0x30, 0x93, 0xC5, 0xFD));
    canvas->DrawCircle(gfx::PointF(cx, cy), 13.2f, track);

    const float rot_deg =
        anim_enabled ? static_cast<float>(std::fmod(t * 240.0, 360.0)) : 260.f;
    const SkMatrix rot = SkMatrix::RotateDeg(rot_deg, center);
    const SkColor4f sweep_colors[6] = {
        SkColor4f::FromColor(SK_ColorTRANSPARENT),
        SkColor4f::FromColor(SK_ColorTRANSPARENT),
        SkColor4f::FromColor(SkColorSetARGB(0x66, 0x38, 0xBD, 0xF8)),
        SkColor4f::FromColor(SkColorSetARGB(0xD8, 0x60, 0xA5, 0xFA)),
        SkColor4f::FromColor(SkColorSetARGB(0xFF, 0xF0, 0xF9, 0xFF)),
        SkColor4f::FromColor(SK_ColorTRANSPARENT),
    };
    const SkScalar sweep_pos[6] = {0.f, 0.50f, 0.72f, 0.90f, 0.98f, 1.f};
    cc::PaintFlags comet_ring;
    comet_ring.setAntiAlias(true);
    comet_ring.setStyle(cc::PaintFlags::kStroke_Style);
    comet_ring.setStrokeWidth(2.1f);
    comet_ring.setShader(cc::PaintShader::MakeSweepGradient(
        cx, cy, sweep_colors, sweep_pos, 6, SkTileMode::kClamp, 0.f, 360.f,
        SkGradient::Interpolation(), 0, &rot));
    canvas->DrawCircle(gfx::PointF(cx, cy), 13.2f, comet_ring);

    // Luminous breathing AI core orb.
    const float orb_pulse =
        anim_enabled ? static_cast<float>(0.5 + 0.5 * std::sin(t * 3.2)) : 0.7f;
    const float glow_r = 8.5f + 1.5f * orb_pulse;
    const SkColor4f glow_colors[3] = {
        SkColor4f::FromColor(SkColorSetARGB(0x68, 0x38, 0xBD, 0xF8)),
        SkColor4f::FromColor(SkColorSetARGB(0x28, 0x60, 0xA5, 0xFA)),
        SkColor4f::FromColor(SK_ColorTRANSPARENT),
    };
    const SkScalar glow_pos[3] = {0.f, 0.45f, 1.f};
    cc::PaintFlags inner_glow;
    inner_glow.setAntiAlias(true);
    inner_glow.setStyle(cc::PaintFlags::kFill_Style);
    inner_glow.setShader(cc::PaintShader::MakeRadialGradient(
        center, glow_r, glow_colors, glow_pos, 3, SkTileMode::kClamp));
    canvas->DrawCircle(gfx::PointF(cx, cy), glow_r, inner_glow);

    const float core_r = 4.2f + 0.6f * orb_pulse;
    const SkColor4f core_colors[3] = {
        SkColor4f::FromColor(SkColorSetRGB(0xFF, 0xFF, 0xFF)),
        SkColor4f::FromColor(SkColorSetRGB(0xBA, 0xE6, 0xFD)),
        SkColor4f::FromColor(SkColorSetRGB(0x3B, 0x82, 0xF6)),
    };
    const SkScalar core_pos[3] = {0.f, 0.55f, 1.f};
    cc::PaintFlags core_orb;
    core_orb.setAntiAlias(true);
    core_orb.setStyle(cc::PaintFlags::kFill_Style);
    core_orb.setShader(cc::PaintShader::MakeRadialGradient(
        SkPoint::Make(cx - 1.2f, cy - 1.2f), core_r * 1.35f, core_colors,
        core_pos, 3, SkTileMode::kClamp));
    canvas->DrawCircle(gfx::PointF(cx, cy), core_r, core_orb);
  }

 private:
  bool ShouldAnimate() const {
    return (state_ == BadgeState::kRunning && spinning_) ||
           state_ == BadgeState::kNeedAction;
  }

  void UpdateTimer() {
    const bool should_run = ShouldAnimate() && TaskRingSpinEnabled();
    if (should_run) {
      if (!timer_.IsRunning()) {
        start_ = base::TimeTicks::Now();
        timer_.Start(FROM_HERE, base::Milliseconds(33),
                     base::BindRepeating(&views::View::SchedulePaint,
                                         base::Unretained(this)));
      }
    } else {
      timer_.Stop();
    }
  }

  BadgeState state_ = BadgeState::kRunning;
  bool spinning_ = false;
  base::TimeTicks start_;
  base::RepeatingTimer timer_;
};

BEGIN_METADATA(SpaceOverlayView, SpinningStarView)
END_METADATA

// Single unified full-window topmost scrim (0, 0, window.w, window.h):
// Covers tabstrip + toolbar + bookmarks + webpage seamlessly in ONE continuous
// GPU pass (zero seam between top chrome and webpage), with:
//  1. Continuous full-window 7x7dip dot matrix + flowing diagonal shimmer
//     waves + cursor radial spotlight.
//  2. Clockwise-orbiting perimeter blue/cyan flowing aura wrapping all 4
//     window edges (including seamless soft top wash over the tabstrip/toolbar).
//  3. Crisp circular cutout around the top-right global Spaces/Task-count
//     button so it shines clearly above the wash and stays clickable.
class SpaceOverlayView::AgentControlScrimView : public views::View {
  METADATA_HEADER(AgentControlScrimView, views::View)

 public:
  AgentControlScrimView() : dot_shader_(CreateDotMatrixShader()) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetCanProcessEventsWithinSubtree(true);
  }

  ~AgentControlScrimView() override = default;

  void SetActive(bool active) {
    const bool was_active = active_;
    active_ = active;
    SetVisible(active_);
    if (active_ && !was_active) {
      start_ = base::TimeTicks::Now();
    } else if (!active_) {
      nudge_until_ = base::TimeTicks();
    }
    UpdateTimer();
    SchedulePaint();
  }

  void RefreshPref() {
    UpdateTimer();
    SchedulePaint();
  }

  void SetCursorPosition(std::optional<gfx::PointF> pos) { cursor_pos_ = pos; }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!active_) {
      return false;
    }
    TriggerLockNudge();
    return true;
  }

  bool OnMouseDragged(const ui::MouseEvent& event) override { return active_; }

  void OnMouseReleased(const ui::MouseEvent& event) override {}

  bool OnMouseWheel(const ui::MouseWheelEvent& event) override {
    if (!active_) {
      return false;
    }
    TriggerLockNudge();
    return true;
  }

  void OnGestureEvent(ui::GestureEvent* event) override {
    if (!active_) {
      return;
    }
    TriggerLockNudge();
    event->SetHandled();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    if (!active_ || width() <= 0 || height() <= 0) {
      return;
    }
    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    const bool show_glass = GlassFrameEnabled();
    const bool animate = AmbientEffectsEnabled();
    const double t =
        animate ? (base::TimeTicks::Now() - start_).InSecondsF() : 0.0;
    const float breathe =
        animate
            ? 0.88f + 0.12f * static_cast<float>(0.5 + 0.5 * std::sin(t * 2.0))
            : 1.0f;
    const SkRect full = SkRect::MakeWH(w, h);
    cc::PaintCanvas* sk = canvas->sk_canvas();

    // --- Layer 1: Continuous full-window shimmering dot matrix --------------
    if (show_glass) {
      cc::PaintFlags layer_flags;
      sk->saveLayer(full, layer_flags);

      cc::PaintFlags dots;
      dots.setAntiAlias(true);
      dots.setStyle(cc::PaintFlags::kFill_Style);
      dots.setShader(dot_shader_);
      sk->drawRect(full, dots);

      cc::PaintFlags base_mod;
      base_mod.setBlendMode(SkBlendMode::kSrcIn);
      base_mod.setColor(SkColorSetARGB(0x24, 0x94, 0xB8, 0xF0));
      sk->drawRect(full, base_mod);

      // Primary diagonal flowing shimmer wave.
      const float wave_u = static_cast<float>(std::fmod(t * 0.34, 1.0));
      const float span = w + h;
      const float wave_offset = (wave_u * 2.2f - 0.6f) * span;
      const SkPoint wave_pts[2] = {
          SkPoint::Make(wave_offset - 260.f, -80.f),
          SkPoint::Make(wave_offset + 260.f, h + 80.f),
      };
      const SkColor4f wave_colors[3] = {
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
          SkColor4f::FromColor(SkColorSetARGB(0xB8, 0x25, 0x63, 0xEB)),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      const SkScalar wave_pos[3] = {0.f, 0.5f, 1.f};
      cc::PaintFlags wave_mod;
      wave_mod.setBlendMode(SkBlendMode::kSrcATop);
      wave_mod.setShader(cc::PaintShader::MakeLinearGradient(
          wave_pts, wave_colors, wave_pos, 3, SkTileMode::kClamp));
      sk->drawRect(full, wave_mod);

      // Secondary counter-flowing bright cyan shimmer wave.
      const float wave2_u = static_cast<float>(std::fmod(t * 0.23 + 0.5, 1.0));
      const float wave2_x = (1.3f - wave2_u * 1.6f) * w;
      const SkPoint w2_pts[2] = {
          SkPoint::Make(wave2_x - 200.f, h),
          SkPoint::Make(wave2_x + 200.f, 0.f),
      };
      const SkColor4f w2_colors[3] = {
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
          SkColor4f::FromColor(SkColorSetARGB(0x96, 0x06, 0xB6, 0xD4)),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      cc::PaintFlags wave2_mod;
      wave2_mod.setBlendMode(SkBlendMode::kSrcATop);
      wave2_mod.setShader(cc::PaintShader::MakeLinearGradient(
          w2_pts, w2_colors, wave_pos, 3, SkTileMode::kClamp));
      sk->drawRect(full, wave2_mod);

      // Smooth 7-stop Gaussian radial spotlight illuminating dots around the
      // cursor with zero visible circular edge.
      if (cursor_pos_.has_value()) {
        const SkPoint cp = SkPoint::Make(cursor_pos_->x(), cursor_pos_->y());
        const SkColor4f spot_colors[7] = {
            SkColor4f::FromColor(SkColorSetARGB(0xEC, 0xFF, 0xFF, 0xFF)),
            SkColor4f::FromColor(SkColorSetARGB(0xB8, 0xEC, 0xF5, 0xFF)),
            SkColor4f::FromColor(SkColorSetARGB(0x78, 0xD2, 0xE7, 0xFF)),
            SkColor4f::FromColor(SkColorSetARGB(0x42, 0xB4, 0xD6, 0xFF)),
            SkColor4f::FromColor(SkColorSetARGB(0x1E, 0x98, 0xC4, 0xFF)),
            SkColor4f::FromColor(SkColorSetARGB(0x09, 0x7E, 0xB4, 0xFF)),
            SkColor4f::FromColor(SK_ColorTRANSPARENT),
        };
        const SkScalar spot_pos[7] = {0.f, 0.16f, 0.34f, 0.52f,
                                      0.70f, 0.86f, 1.f};
        cc::PaintFlags spot;
        spot.setBlendMode(SkBlendMode::kSrcATop);
        spot.setShader(cc::PaintShader::MakeRadialGradient(
            cp, 170.f, spot_colors, spot_pos, 7, SkTileMode::kClamp));
        sk->drawRect(full, spot);
      }

      sk->restore();
    }

    // --- Layer 2: Wide, even, fluid full-screen atmospheric gradient --------
    if (show_glass) {
      const float cx = w * 0.5f;
      const float cy = h * 0.5f;
      const auto c_alpha = [breathe](float a, U8CPU r, U8CPU g, U8CPU b) {
        return SkColor4f::FromColor(SkColorSetARGB(
            static_cast<U8CPU>(std::lround(a * breathe * 255.f)), r, g, b));
      };

      // Pass 1: Light, swaying full-viewport vertical atmospheric veil.
      const float sway_x = w * 0.18f * static_cast<float>(std::sin(t * 0.85));
      const SkPoint vert_pts[2] = {SkPoint::Make(cx + sway_x, 0.f),
                                   SkPoint::Make(cx - sway_x, h)};
      const SkColor4f vert_colors[6] = {
          c_alpha(0.16f, 0x58, 0xA4, 0xFC),
          c_alpha(0.09f, 0x72, 0xB4, 0xFD),
          c_alpha(0.035f, 0x92, 0xC6, 0xFE),
          c_alpha(0.03f, 0x92, 0xC6, 0xFE),
          c_alpha(0.06f, 0x6E, 0xB0, 0xFC),
          c_alpha(0.11f, 0x52, 0x9C, 0xFA),
      };
      const SkScalar vert_pos[6] = {0.f, 0.18f, 0.42f, 0.68f, 0.88f, 1.f};
      cc::PaintFlags vert_fill;
      vert_fill.setAntiAlias(true);
      vert_fill.setStyle(cc::PaintFlags::kFill_Style);
      vert_fill.setShader(cc::PaintShader::MakeLinearGradient(
          vert_pts, vert_colors, vert_pos, 6, SkTileMode::kClamp));
      canvas->DrawRect(gfx::RectF(0.f, 0.f, w, h), vert_fill);

      // Pass 2: Full-viewport elliptical radial falloff kept airy so flowing
      // aurora waves stand out vividly across the whole page.
      const float base_r = 100.f;
      SkMatrix centered_ellip;
      centered_ellip.setTranslate(cx, cy);
      centered_ellip.preScale((w * 0.62f) / base_r, (h * 0.62f) / base_r);
      centered_ellip.preTranslate(-cx, -cy);
      const SkColor4f rad_colors[7] = {
          c_alpha(0.01f, 0x68, 0xB2, 0xFD),
          c_alpha(0.02f, 0x68, 0xB2, 0xFD),
          c_alpha(0.05f, 0x62, 0xAC, 0xFC),
          c_alpha(0.09f, 0x5A, 0xA4, 0xFB),
          c_alpha(0.14f, 0x52, 0x9E, 0xFA),
          c_alpha(0.19f, 0x4E, 0x9A, 0xF9),
          c_alpha(0.23f, 0x4A, 0x98, 0xF8),
      };
      const SkScalar rad_pos[7] = {0.f, 0.30f, 0.52f, 0.72f, 0.86f, 0.95f, 1.f};
      cc::PaintFlags radial_veil;
      radial_veil.setAntiAlias(true);
      radial_veil.setStyle(cc::PaintFlags::kFill_Style);
      radial_veil.setShader(cc::PaintShader::MakeRadialGradient(
          SkPoint::Make(cx, cy), base_r, rad_colors, rad_pos, 7,
          SkTileMode::kClamp, SkGradient::Interpolation(), 0, &centered_ellip));
      canvas->DrawRect(gfx::RectF(0.f, 0.f, w, h), radial_veil);

      // Pass 3: Three contrasting cool-spectrum flowing full-screen aurora
      // lobes with brisk ~5-7s Lissajous orbits.
      const float max_dim = std::max(w, h);
      const SkScalar lobe_pos[6] = {0.f, 0.22f, 0.44f, 0.66f, 0.85f, 1.f};

      const SkPoint lobe1_c = SkPoint::Make(
          cx + w * 0.42f * static_cast<float>(std::cos(t * 1.15)),
          cy + h * 0.38f * static_cast<float>(std::sin(t * 0.92)));
      const SkColor4f lobe1_colors[6] = {
          c_alpha(0.26f, 0x25, 0x63, 0xEB),
          c_alpha(0.19f, 0x3B, 0x82, 0xF6),
          c_alpha(0.12f, 0x4F, 0x94, 0xFA),
          c_alpha(0.06f, 0x68, 0xAE, 0xFC),
          c_alpha(0.02f, 0x88, 0xC4, 0xFE),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      cc::PaintFlags lobe1;
      lobe1.setAntiAlias(true);
      lobe1.setStyle(cc::PaintFlags::kFill_Style);
      lobe1.setShader(cc::PaintShader::MakeRadialGradient(
          lobe1_c, max_dim * 0.50f, lobe1_colors, lobe_pos, 6,
          SkTileMode::kClamp));
      canvas->DrawRect(gfx::RectF(0.f, 0.f, w, h), lobe1);

      const SkPoint lobe2_c = SkPoint::Make(
          cx - w * 0.40f * static_cast<float>(std::sin(t * 0.96)),
          cy + h * 0.36f * static_cast<float>(std::cos(t * 1.32)));
      const SkColor4f lobe2_colors[6] = {
          c_alpha(0.24f, 0x06, 0xB6, 0xD4),
          c_alpha(0.17f, 0x38, 0xBD, 0xF8),
          c_alpha(0.10f, 0x5C, 0xCE, 0xFA),
          c_alpha(0.05f, 0x7D, 0xDD, 0xFC),
          c_alpha(0.015f, 0xA5, 0xE8, 0xFE),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      cc::PaintFlags lobe2;
      lobe2.setAntiAlias(true);
      lobe2.setStyle(cc::PaintFlags::kFill_Style);
      lobe2.setShader(cc::PaintShader::MakeRadialGradient(
          lobe2_c, max_dim * 0.46f, lobe2_colors, lobe_pos, 6,
          SkTileMode::kClamp));
      canvas->DrawRect(gfx::RectF(0.f, 0.f, w, h), lobe2);

      const SkPoint lobe3_c = SkPoint::Make(
          cx + w * 0.36f * static_cast<float>(std::cos(t * 0.82 + 2.2)),
          cy - h * 0.34f * static_cast<float>(std::sin(t * 1.08 + 1.1)));
      const SkColor4f lobe3_colors[6] = {
          c_alpha(0.18f, 0x63, 0x66, 0xF1),
          c_alpha(0.13f, 0x81, 0x8C, 0xF8),
          c_alpha(0.08f, 0x90, 0xA0, 0xFB),
          c_alpha(0.04f, 0xA8, 0xB8, 0xFD),
          c_alpha(0.01f, 0xC4, 0xD2, 0xFE),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      cc::PaintFlags lobe3;
      lobe3.setAntiAlias(true);
      lobe3.setStyle(cc::PaintFlags::kFill_Style);
      lobe3.setShader(cc::PaintShader::MakeRadialGradient(
          lobe3_c, max_dim * 0.44f, lobe3_colors, lobe_pos, 6,
          SkTileMode::kClamp));
      canvas->DrawRect(gfx::RectF(0.f, 0.f, w, h), lobe3);

      // Pass 3b: Full-screen diagonal liquid light sheen wave sweeping smoothly
      // from top-left to bottom-right.
      const float sheen_u = static_cast<float>(std::fmod(t * 0.31, 1.0));
      const float diag_span = w + h;
      const float band_half = 0.24f * diag_span;
      const float center_pos = (sheen_u * 1.8f - 0.4f) * diag_span;
      const SkPoint sheen_pts[2] = {
          SkPoint::Make(center_pos - band_half, -band_half * 0.35f),
          SkPoint::Make(center_pos + band_half, h + band_half * 0.35f),
      };
      const SkColor4f sheen_colors[5] = {
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
          c_alpha(0.13f, 0x38, 0xBD, 0xF8),
          c_alpha(0.19f, 0x7D, 0xD3, 0xFC),
          c_alpha(0.11f, 0x63, 0x66, 0xF1),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      const SkScalar sheen_pos[5] = {0.f, 0.26f, 0.50f, 0.74f, 1.f};
      cc::PaintFlags sheen_wave;
      sheen_wave.setAntiAlias(true);
      sheen_wave.setStyle(cc::PaintFlags::kFill_Style);
      sheen_wave.setShader(cc::PaintShader::MakeLinearGradient(
          sheen_pts, sheen_colors, sheen_pos, 5, SkTileMode::kClamp));
      canvas->DrawRect(gfx::RectF(0.f, 0.f, w, h), sheen_wave);

      // Pass 4: Smoothly orbiting wide soft halo with clear light/dark contrast.
      const float angle1 = static_cast<float>(std::fmod(t * 78.0, 360.0));
      const SkMatrix rot1 = SkMatrix::RotateDeg(angle1, {cx, cy});
      const SkColor4f halo_colors[6] = {
          c_alpha(0.04f, 0x3B, 0x82, 0xF6),
          c_alpha(0.26f, 0x38, 0xBD, 0xF8),
          c_alpha(0.05f, 0x25, 0x63, 0xEB),
          c_alpha(0.24f, 0x60, 0xA5, 0xFA),
          c_alpha(0.04f, 0x4F, 0x46, 0xE5),
          c_alpha(0.04f, 0x3B, 0x82, 0xF6),
      };
      const SkScalar halo_pos[6] = {0.f, 0.20f, 0.44f, 0.68f, 0.88f, 1.f};
      cc::PaintFlags soft_halo;
      soft_halo.setAntiAlias(true);
      soft_halo.setStyle(cc::PaintFlags::kStroke_Style);
      soft_halo.setStrokeWidth(28.f);
      soft_halo.setShader(cc::PaintShader::MakeSweepGradient(
          cx, cy, halo_colors, halo_pos, 6, SkTileMode::kClamp, 0.f, 360.f,
          SkGradient::Interpolation(), 0, &rot1));
      soft_halo.setImageFilter(sk_make_sp<cc::BlurPaintFilter>(
          36.f, 36.f, SkTileMode::kClamp, nullptr));
      canvas->DrawRoundRect(gfx::RectF(0.f, 0.f, w, h), 14.f, soft_halo);
    }

    // --- Layer 3: Lock nudge pill when human clicks locked window -----------
    const base::TimeTicks now = base::TimeTicks::Now();
    if (!nudge_until_.is_null() && now >= nudge_until_) {
      nudge_until_ = base::TimeTicks();
      UpdateTimer();
    }
    if (!nudge_until_.is_null() && now < nudge_until_) {
      const double rem = (nudge_until_ - now).InSecondsF();
      const float alpha = static_cast<float>(std::clamp(rem / 0.35, 0.0, 1.0));
      const std::u16string text = u"Agent 正在控制中，点击下方「接管」可手动操作";
      const gfx::FontList font =
          gfx::FontList().DeriveWithSizeDelta(-1).DeriveWithWeight(
              gfx::Font::Weight::MEDIUM);
      const float tw = gfx::GetStringWidthF(text, font);
      const float pw = tw + 28.f;
      const float ph = 32.f;
      const float px = (w - pw) * 0.5f;
      const float py = h - kPillHeight - kPillBottomMargin - ph - 14.f;
      const gfx::RectF pr(px, py, pw, ph);

      cc::PaintFlags shadow;
      shadow.setAntiAlias(true);
      shadow.setStyle(cc::PaintFlags::kFill_Style);
      shadow.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(48.f * alpha)), 0x0F, 0x17, 0x2A));
      gfx::RectF sr = pr;
      sr.Offset(0.f, 3.f);
      canvas->DrawRoundRect(sr, ph * 0.5f, shadow);

      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setStyle(cc::PaintFlags::kFill_Style);
      bg.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(246.f * alpha)), 0xFF, 0xFF, 0xFF));
      canvas->DrawRoundRect(pr, ph * 0.5f, bg);

      const gfx::Rect tr(static_cast<int>(std::lround(px + 14.f)),
                         static_cast<int>(std::lround(py)),
                         static_cast<int>(std::lround(pw - 28.f)),
                         static_cast<int>(std::lround(ph)));
      canvas->DrawStringRectWithFlags(
          text, font,
          SkColorSetARGB(static_cast<U8CPU>(std::lround(255.f * alpha)), 0x1F,
                         0x23, 0x29),
          tr,
          gfx::Canvas::TEXT_ALIGN_CENTER | gfx::Canvas::NO_SUBPIXEL_RENDERING);
    }
  }

  void TriggerLockNudge() {
    nudge_until_ = base::TimeTicks::Now() + base::Milliseconds(2200);
    UpdateTimer();
    SchedulePaint();
  }

 private:
  void UpdateTimer() {
    const bool need_nudge_anim =
        !nudge_until_.is_null() && base::TimeTicks::Now() < nudge_until_;
    const bool need_ambient_anim =
        active_ && GlassFrameEnabled() && AmbientEffectsEnabled();
    if (active_ && (need_ambient_anim || need_nudge_anim)) {
      if (!timer_.IsRunning()) {
        timer_.Start(FROM_HERE, base::Milliseconds(25),
                     base::BindRepeating(&views::View::SchedulePaint,
                                         base::Unretained(this)));
      }
    } else {
      timer_.Stop();
    }
  }

  sk_sp<cc::PaintShader> dot_shader_;
  bool active_ = false;
  std::optional<gfx::PointF> cursor_pos_;
  base::TimeTicks start_;
  base::TimeTicks nudge_until_;
  base::RepeatingTimer timer_;
};

BEGIN_METADATA(SpaceOverlayView, AgentControlScrimView)
END_METADATA

// Animated Agent cursor: dark pointer arrow + pure white action bubble +
// soft radial spotlight halo. Coordinates are in FullWindowAgentStage space.
class SpaceOverlayView::AgentCursorView : public views::View {
  METADATA_HEADER(AgentCursorView, views::View)

 public:
  AgentCursorView() {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetCanProcessEventsWithinSubtree(false);
    SetVisible(false);
  }

  ~AgentCursorView() override = default;

  void SetPositionCallback(
      base::RepeatingCallback<void(std::optional<gfx::PointF>)> cb) {
    pos_callback_ = std::move(cb);
  }

  void SetDriving(bool driving, const std::string& default_label) {
    driving_ = driving;
    if (!driving_) {
      HideNow();
      return;
    }
    if (!has_pos_ && AgentSpriteEnabled()) {
      const float cx = width() > 0 ? static_cast<float>(width()) * 0.44f : 420.f;
      const float cy = height() > 0 ? static_cast<float>(height()) * 0.46f : 320.f;
      ShowAction(cx, cy,
                 default_label.empty() ? "正在浏览网页" : default_label,
                 /*trigger_ripple=*/false);
    } else if (!default_label.empty()) {
      label_ = base::UTF8ToUTF16(default_label);
      last_action_time_ = base::TimeTicks::Now();
      SchedulePaint();
    }
  }

  void RefreshPref() {
    if (!AgentSpriteEnabled()) {
      HideNow();
      return;
    }
    if (driving_) {
      SetDriving(true, "");
    }
    SchedulePaint();
  }

  void ShowAction(std::optional<double> x,
                  std::optional<double> y,
                  const std::string& label,
                  bool trigger_ripple) {
    if (!AgentSpriteEnabled()) {
      HideNow();
      return;
    }
    if (x.has_value() && y.has_value()) {
      const float nx = std::clamp(static_cast<float>(*x), 8.f,
                                  std::max(8.f, static_cast<float>(width()) - 8.f));
      const float ny = std::clamp(static_cast<float>(*y), 8.f,
                                  std::max(8.f, static_cast<float>(height()) - 8.f));
      if (!has_pos_) {
        cur_x_ = nx;
        cur_y_ = ny;
      }
      target_x_ = nx;
      target_y_ = ny;
      has_pos_ = true;
    } else if (!has_pos_) {
      cur_x_ = target_x_ =
          width() > 0 ? static_cast<float>(width()) * 0.44f : 420.f;
      cur_y_ = target_y_ =
          height() > 0 ? static_cast<float>(height()) * 0.46f : 320.f;
      has_pos_ = true;
    }

    if (!label.empty()) {
      label_ = base::UTF8ToUTF16(label);
    } else if (label_.empty()) {
      label_ = u"正在浏览网页";
    }
    last_action_time_ = base::TimeTicks::Now();
    if (trigger_ripple) {
      ripple_start_ = last_action_time_;
      ripple_x_ = target_x_;
      ripple_y_ = target_y_;
    }
    if (pos_callback_) {
      pos_callback_.Run(gfx::PointF(cur_x_, cur_y_));
    }
    SetVisible(true);
    if (!timer_.IsRunning()) {
      timer_.Start(FROM_HERE, base::Milliseconds(16), this,
                   &AgentCursorView::OnTick);
    }
    SchedulePaint();
  }

  void HideNow() {
    timer_.Stop();
    has_pos_ = false;
    label_.clear();
    ripple_start_ = base::TimeTicks();
    if (pos_callback_) {
      pos_callback_.Run(std::nullopt);
    }
    SetVisible(false);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    if (!has_pos_ || !AgentSpriteEnabled()) {
      return;
    }
    const base::TimeTicks now = base::TimeTicks::Now();
    const double idle_sec = (now - last_action_time_).InSecondsF();
    float opacity = 1.f;
    if (!driving_ && idle_sec > 3.2) {
      opacity = static_cast<float>(
          std::clamp(1.0 - (idle_sec - 3.2) / 0.5, 0.0, 1.0));
    }
    if (opacity <= 0.01f) {
      return;
    }

    if (!ripple_start_.is_null()) {
      const double rt = (now - ripple_start_).InSecondsF();
      constexpr double kRippleDur = 0.52;
      if (rt >= 0.0 && rt < kRippleDur) {
        const float p = static_cast<float>(rt / kRippleDur);
        const float ease = 1.f - (1.f - p) * (1.f - p);
        const float radius = 6.f + ease * 22.f;
        const U8CPU alpha =
            static_cast<U8CPU>(std::lround((1.f - p) * 200.f * opacity));
        cc::PaintFlags ring;
        ring.setAntiAlias(true);
        ring.setStyle(cc::PaintFlags::kStroke_Style);
        ring.setStrokeWidth(2.f);
        ring.setColor(SkColorSetARGB(alpha, 0x3B, 0x82, 0xF6));
        canvas->DrawCircle(gfx::PointF(ripple_x_, ripple_y_), radius, ring);
      }
    }

    float float_dy = 0.f;
    if (AgentCursorFloatEnabled() && idle_sec > 0.25) {
      float_dy = static_cast<float>(std::sin((idle_sec - 0.25) * 2.6) * 2.5);
    }
    const float px = cur_x_;
    const float py = cur_y_ + float_dy;

    // Soft 6-stop Gaussian spotlight halo directly underneath the pointer
    // (zero visible circular cutoff).
    {
      const auto ha = [opacity](float a, U8CPU r, U8CPU g, U8CPU b) {
        return SkColor4f::FromColor(SkColorSetARGB(
            static_cast<U8CPU>(std::lround(a * opacity * 255.f)), r, g, b));
      };
      const SkColor4f halo_c[6] = {
          ha(0.32f, 0xFF, 0xFF, 0xFF),
          ha(0.20f, 0xE8, 0xF3, 0xFF),
          ha(0.11f, 0xC6, 0xE0, 0xFF),
          ha(0.05f, 0xA0, 0xCB, 0xFF),
          ha(0.015f, 0x82, 0xBA, 0xFF),
          SkColor4f::FromColor(SK_ColorTRANSPARENT),
      };
      const SkScalar halo_p[6] = {0.f, 0.20f, 0.40f, 0.62f, 0.82f, 1.f};
      cc::PaintFlags halo;
      halo.setAntiAlias(true);
      halo.setStyle(cc::PaintFlags::kFill_Style);
      halo.setShader(cc::PaintShader::MakeRadialGradient(
          SkPoint::Make(px + 6.f, py + 8.f), 145.f, halo_c, halo_p, 6,
          SkTileMode::kClamp));
      canvas->DrawCircle(gfx::PointF(px + 6.f, py + 8.f), 145.f, halo);
    }

    auto make_arrow = [](float ox, float oy) {
      SkPathBuilder builder;
      builder.moveTo(ox, oy);
      builder.lineTo(ox + 0.8f, oy + 16.5f);
      builder.lineTo(ox + 5.0f, oy + 12.6f);
      builder.lineTo(ox + 11.8f, oy + 12.2f);
      builder.close();
      return builder.detach();
    };

    cc::PaintFlags shadow;
    shadow.setAntiAlias(true);
    shadow.setStyle(cc::PaintFlags::kFill_Style);
    shadow.setColor(SkColorSetARGB(
        static_cast<U8CPU>(std::lround(60 * opacity)), 0x0A, 0x10, 0x1E));
    canvas->DrawPath(make_arrow(px + 1.f, py + 2.f), shadow);

    const SkPath arrow = make_arrow(px, py);
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setColor(SkColorSetARGB(
        static_cast<U8CPU>(std::lround(255 * opacity)), 0x18, 0x1B, 0x20));
    canvas->DrawPath(arrow, fill);

    cc::PaintFlags stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(cc::PaintFlags::kStroke_Style);
    stroke.setStrokeWidth(1.5f);
    stroke.setStrokeJoin(cc::PaintFlags::kRound_Join);
    stroke.setColor(SkColorSetARGB(
        static_cast<U8CPU>(std::lround(255 * opacity)), 0xFF, 0xFF, 0xFF));
    canvas->DrawPath(arrow, stroke);

    if (!label_.empty()) {
      const gfx::FontList font =
          gfx::FontList().DeriveWithSizeDelta(0).DeriveWithWeight(
              gfx::Font::Weight::MEDIUM);
      constexpr float kMaxTextW = 240.f;
      const std::u16string text =
          gfx::ElideText(label_, font, kMaxTextW, gfx::ELIDE_TAIL);
      const float text_w = std::ceil(gfx::GetStringWidthF(text, font));
      const float pill_h = 30.f;
      const float pill_w = std::max(60.f, text_w + 30.f);

      float bx = px + 14.f;
      float by = py + 16.f;
      if (bx + pill_w > static_cast<float>(width()) - 12.f) {
        bx = std::max(10.f, px - pill_w - 8.f);
      }
      if (by + pill_h > static_cast<float>(height()) - 12.f) {
        by = std::max(10.f, py - pill_h - 8.f);
      }
      const gfx::RectF pill_rect(bx, by, pill_w, pill_h);

      cc::PaintFlags pill_shadow;
      pill_shadow.setAntiAlias(true);
      pill_shadow.setStyle(cc::PaintFlags::kFill_Style);
      pill_shadow.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(46 * opacity)), 0x0F, 0x17, 0x2A));
      gfx::RectF shadow_rect = pill_rect;
      shadow_rect.Offset(0.f, 3.f);
      canvas->DrawRoundRect(shadow_rect, pill_h * 0.5f, pill_shadow);

      cc::PaintFlags pill_bg;
      pill_bg.setAntiAlias(true);
      pill_bg.setStyle(cc::PaintFlags::kFill_Style);
      pill_bg.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(250 * opacity)), 0xFF, 0xFF, 0xFF));
      canvas->DrawRoundRect(pill_rect, pill_h * 0.5f, pill_bg);

      cc::PaintFlags pill_border;
      pill_border.setAntiAlias(true);
      pill_border.setStyle(cc::PaintFlags::kStroke_Style);
      pill_border.setStrokeWidth(0.9f);
      pill_border.setColor(SkColorSetARGB(
          static_cast<U8CPU>(std::lround(36 * opacity)), 0x0F, 0x17, 0x2A));
      canvas->DrawRoundRect(pill_rect, pill_h * 0.5f, pill_border);

      const gfx::Rect text_rect(
          static_cast<int>(std::floor(bx)),
          static_cast<int>(std::lround(by)),
          static_cast<int>(std::ceil(pill_w)),
          static_cast<int>(std::lround(pill_h)));
      canvas->DrawStringRectWithFlags(
          text, font,
          SkColorSetARGB(static_cast<U8CPU>(std::lround(255 * opacity)), 0x1D,
                         0x21, 0x29),
          text_rect,
          gfx::Canvas::TEXT_ALIGN_CENTER | gfx::Canvas::NO_SUBPIXEL_RENDERING);
    }
  }

 private:
  void OnTick() {
    const base::TimeTicks now = base::TimeTicks::Now();
    const double idle_sec = (now - last_action_time_).InSecondsF();
    if (!AgentSpriteEnabled() || (!driving_ && idle_sec > 3.8)) {
      HideNow();
      return;
    }
    constexpr float kLerp = 0.20f;
    cur_x_ += (target_x_ - cur_x_) * kLerp;
    cur_y_ += (target_y_ - cur_y_) * kLerp;
    if (std::abs(target_x_ - cur_x_) < 0.3f) cur_x_ = target_x_;
    if (std::abs(target_y_ - cur_y_) < 0.3f) cur_y_ = target_y_;
    if (pos_callback_) {
      pos_callback_.Run(gfx::PointF(cur_x_, cur_y_));
    }
    SchedulePaint();
  }

  base::RepeatingCallback<void(std::optional<gfx::PointF>)> pos_callback_;
  bool driving_ = false;
  bool has_pos_ = false;
  float cur_x_ = 0.f;
  float cur_y_ = 0.f;
  float target_x_ = 0.f;
  float target_y_ = 0.f;
  std::u16string label_;
  base::TimeTicks last_action_time_;
  base::TimeTicks ripple_start_;
  float ripple_x_ = 0.f;
  float ripple_y_ = 0.f;
  base::RepeatingTimer timer_;
};

BEGIN_METADATA(SpaceOverlayView, AgentCursorView)
END_METADATA

// Single topmost full-window container hosted on BrowserView. Owns |scrim_|,
// |cursor_|, and |pill_| so the entire window gets ONE unified overlay layer
// with zero chrome/content seam, while passing clicks through the top-left
// traffic lights and top-right global Spaces/Task-count button.
class SpaceOverlayView::FullWindowAgentStage
    : public views::View,
      public views::ViewTargeterDelegate {
  METADATA_HEADER(FullWindowAgentStage, views::View)

 public:
  FullWindowAgentStage(base::RepeatingClosure on_take_over,
                       base::RepeatingClosure on_stop) {
    SetProperty(views::kViewIgnoredByLayoutKey, true);
    SetCanProcessEventsWithinSubtree(true);
    SetEventTargeter(std::make_unique<views::ViewTargeter>(this));

    scrim_ = AddChildView(std::make_unique<AgentControlScrimView>());
    scrim_->SetVisible(false);

    cursor_ = AddChildView(std::make_unique<AgentCursorView>());
    cursor_->SetPositionCallback(base::BindRepeating(
        &AgentControlScrimView::SetCursorPosition, base::Unretained(scrim_)));

    pill_ = AddChildView(std::make_unique<views::View>());
    pill_->SetPaintToLayer();
    pill_->layer()->SetFillsBoundsOpaquely(false);
    pill_->SetBackground(std::make_unique<PillBackground>());
    pill_->SetVisible(false);

    auto* row = pill_->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(10, 12, 10, 11), 10));
    row->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    spinner_ = pill_->AddChildView(std::make_unique<SpinningStarView>());
    status_ring_ = pill_->AddChildView(std::make_unique<TaskStatusRingView>());
    status_ring_->SetVisible(false);

    auto* text = pill_->AddChildView(std::make_unique<views::View>());
    auto* text_col = text->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), 2));
    title_label_ = MakePillLabel(text, kPillTitle, true);
    status_label_ = MakePillLabel(text, kStatusSky, false);
    text_col->SetFlexForView(title_label_, 1);
    row->SetFlexForView(text, 1);

    auto* takeover_btn =
        pill_->AddChildView(std::make_unique<PillActionButton>(
            std::move(on_take_over),
            l10n_util::GetStringUTF16(IDS_BROWSEOKAY_TAKE_OVER)));
    StylePillButton(takeover_btn, kTakeOverFill, kTakeOverHoverFill,
                    kTakeOverPressFill, kTakeOverBorder, kPillTitle);
    takeover_button_ = takeover_btn;

    auto* stop_btn = pill_->AddChildView(std::make_unique<PillActionButton>(
        std::move(on_stop), l10n_util::GetStringUTF16(IDS_BROWSEOKAY_STOP)));
    StylePillButton(stop_btn, kStopFill, kStopHoverFill, kStopPressFill,
                    kStopBorder, kStopText);
    stop_button_ = stop_btn;
  }

  ~FullWindowAgentStage() override = default;

  void RefreshFromSpace(const Space& space) {
    if (title_label_) {
      const std::string& display_title = !space.temporary_agent_title().empty()
                                             ? space.temporary_agent_title()
                                             : space.name();
      const std::u16string name =
          display_title.empty()
              ? l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_TASK)
              : base::UTF8ToUTF16(display_title);
      title_label_->SetText(name);
    }
    if (status_label_) {
      status_label_->SetText(StatusLineFor(space));
      status_label_->SetEnabledColor(StatusColorFor(space));
    }

    const bool ended = space.task_status() == TaskStatus::kDone ||
                       space.task_status() == TaskStatus::kFailed;
    agent_driving_ = space.ownership() == "agent" && !space.user_in_control() &&
                     space.task_status() == TaskStatus::kRunning;

    if (spinner_) {
      spinner_->SetVisible(!ended);
      SpinningStarView::BadgeState badge_state =
          SpinningStarView::BadgeState::kUserTakeover;
      if (agent_driving_) {
        badge_state = SpinningStarView::BadgeState::kRunning;
      } else if (NeedsAttentionFor(space)) {
        badge_state = SpinningStarView::BadgeState::kNeedAction;
      }
      spinner_->SetBadgeState(badge_state, agent_driving_);
    }
    if (status_ring_) {
      const TaskRingPhase phase = RingPhaseFor(space);
      status_ring_->SetPhase(phase);
      status_ring_->SetVisible(ended);
    }
    if (takeover_button_) {
      const bool give_back = space.user_in_control();
      takeover_button_->SetVisible(!ended && space.IsAssignedToAgent());
      takeover_button_->SetText(l10n_util::GetStringUTF16(
          give_back ? IDS_BROWSEOKAY_RETURN_TO_AGENT
                    : IDS_BROWSEOKAY_TAKE_OVER));
      if (give_back) {
        StylePillButton(takeover_button_, kReturnFill, kReturnHoverFill,
                        kReturnPressFill, kReturnBorder, SK_ColorWHITE);
      } else {
        StylePillButton(takeover_button_, kTakeOverFill, kTakeOverHoverFill,
                        kTakeOverPressFill, kTakeOverBorder, kPillTitle);
      }
    }
    if (stop_button_) {
      stop_button_->SetVisible(!ended && space.IsAssignedToAgent());
    }

    // No separate split chrome wash: our single full-window scrim washes the
    // entire window seamlessly from y=0 to bottom!
    SetAgentChrome(space.browser(), false);

    if (scrim_) {
      // Keep scrim active during Agent driving so human click/scroll lock stays
      // enforced even if visual border glow/dot matrix is turned off.
      scrim_->SetActive(agent_driving_);
    }
    if (cursor_) {
      cursor_->SetDriving(agent_driving_, space.agent_task_state());
    }
    if (pill_) {
      pill_->SetVisible(PillVisibleFor(space));
    }
    InvalidateLayout();
  }

  void RefreshPrefs() {
    if (spinner_) {
      spinner_->RefreshPref();
    }
    if (scrim_) {
      scrim_->RefreshPref();
    }
    if (cursor_) {
      cursor_->RefreshPref();
    }
    if (status_ring_) {
      status_ring_->RefreshPref();
    }
  }

  void ShowAction(std::optional<double> x,
                  std::optional<double> y,
                  const std::string& label,
                  bool ripple) {
    if (cursor_) {
      cursor_->ShowAction(x, y, label, ripple);
    }
  }

  bool IsAgentDriving() const { return agent_driving_; }

  void TriggerLockNudge() {
    if (scrim_ && scrim_->GetVisible()) {
      scrim_->TriggerLockNudge();
    }
  }

  void Layout(PassKey) override {
    const gfx::Rect bounds = GetLocalBounds();
    if (scrim_) {
      scrim_->SetBoundsRect(bounds);
    }
    if (cursor_) {
      cursor_->SetBoundsRect(bounds);
    }
    if (pill_ && pill_->GetVisible()) {
      const int max_width = std::max(180, bounds.width() - kPillSideMargin * 2);
      const int width = std::min(kPillWidth, max_width);
      const int height = kPillHeight;
      const int x = bounds.x() + (bounds.width() - width) / 2;
      const int y = bounds.bottom() - height - kPillBottomMargin;
      if (pill_->layer()) {
        pill_->layer()->SetRoundedCornerRadius(
            gfx::RoundedCornersF(static_cast<float>(kPillCornerRadius)));
      }
      pill_->SetBounds(x, y, width, height);
    }
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    if (!pill_ || !pill_->GetVisible()) {
      return;
    }
    const gfx::Rect b = pill_->bounds();
    if (b.IsEmpty()) {
      return;
    }
    struct ShadowLayer {
      float expand;
      float offset_y;
      U8CPU alpha;
    };
    constexpr ShadowLayer kShadows[] = {
        {1.f, 2.f, 0x38},
        {5.f, 6.f, 0x24},
        {10.f, 12.f, 0x16},
    };
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kFill_Style);
    for (const auto& s : kShadows) {
      gfx::RectF sr(static_cast<float>(b.x()) - s.expand,
                    static_cast<float>(b.y()) - s.expand + s.offset_y,
                    static_cast<float>(b.width()) + s.expand * 2.f,
                    static_cast<float>(b.height()) + s.expand * 2.f);
      flags.setColor(SkColorSetARGB(s.alpha, 0x05, 0x08, 0x10));
      canvas->DrawRoundRect(sr, static_cast<float>(kPillCornerRadius) + s.expand,
                            flags);
    }
  }

  bool DoesIntersectRect(const views::View* target,
                         const gfx::Rect& rect) const override {
    DCHECK_EQ(target, this);
    if (!GetVisible()) {
      return false;
    }
    if (agent_driving_ && scrim_ && scrim_->GetVisible()) {
      // Pass clicks through top-left macOS traffic lights and the top-right
      // global Spaces/Task-count circular button.
      if (TopRightSpacesCutout(GetLocalBounds()).Intersects(rect) ||
          TopLeftTrafficLightCutout().Intersects(rect)) {
        return false;
      }
      return true;
    }
    if (!pill_ || !pill_->GetVisible()) {
      return false;
    }
    return pill_->bounds().Intersects(rect);
  }

 private:
  raw_ptr<AgentControlScrimView> scrim_ = nullptr;
  raw_ptr<AgentCursorView> cursor_ = nullptr;
  raw_ptr<views::View> pill_ = nullptr;
  raw_ptr<SpinningStarView> spinner_ = nullptr;
  raw_ptr<TaskStatusRingView> status_ring_ = nullptr;
  raw_ptr<views::Label> title_label_ = nullptr;
  raw_ptr<views::Label> status_label_ = nullptr;
  raw_ptr<views::LabelButton> takeover_button_ = nullptr;
  raw_ptr<views::LabelButton> stop_button_ = nullptr;
  bool agent_driving_ = false;
};

BEGIN_METADATA(SpaceOverlayView, FullWindowAgentStage)
END_METADATA

class SpaceOverlayView::SpacesPageDelegate : public content::WebContentsDelegate {
 public:
  explicit SpacesPageDelegate(SpaceOverlayView* owner) : owner_(owner) {}

  void DraggableRegionsChanged(
      const std::vector<blink::mojom::DraggableRegionPtr>& regions,
      content::WebContents*) override {
    if (owner_) {
      owner_->SetHeaderDragRegion(gfx::DraggableRegionsToSkRegion(regions));
    }
  }

  bool HandleKeyboardEvent(
      content::WebContents* source,
      const input::NativeWebKeyboardEvent& event) override {
    if (!owner_ || !owner_->spaces_view_) {
      return false;
    }
    return unhandled_keyboard_event_handler_.HandleKeyboardEvent(
        event, owner_->spaces_view_->GetFocusManager());
  }

 private:
  raw_ptr<SpaceOverlayView> owner_;
  views::UnhandledKeyboardEventHandler unhandled_keyboard_event_handler_;
};

SpaceOverlayView::SpaceOverlayView(int space_id,
                                   BrowserWindowInterface* browser)
    : space_id_(space_id), browser_(browser) {
  SetCanProcessEventsWithinSubtree(false);
  if (g_browser_process && g_browser_process->local_state()) {
    pref_registrar_.Init(g_browser_process->local_state());
    auto cb = base::BindRepeating(&SpaceOverlayView::OnVisualPrefChanged,
                                  base::Unretained(this));
    pref_registrar_.Add(kAmbientEffectsEnabledPref, cb);
    pref_registrar_.Add(kAgentSpriteEnabledPref, cb);
    pref_registrar_.Add(kAgentCursorFloatEnabledPref, cb);
    pref_registrar_.Add(kTaskRingSpinEnabledPref, cb);
    pref_registrar_.Add(kGlassFrameEnabledPref, cb);
  }
}

SpaceOverlayView::~SpaceOverlayView() {
  if (locked_window_) {
    SetAgentKeyboardLockForWindow(locked_window_, false, {});
    locked_window_ = gfx::NativeWindow();
  }
  window_host_observation_.Reset();
  if (global_spaces_button_) {
    if (window_host_ && global_spaces_button_->parent() == window_host_) {
      window_host_->RemoveChildViewT(global_spaces_button_.ExtractAsDangling());
    }
  }
  if (spaces_contents_) {
    spaces_contents_->SetDelegate(nullptr);
  }
  if (spaces_view_) {
    spaces_view_->SetWebContents(nullptr);
    if (window_host_ && spaces_view_->parent() == window_host_) {
      window_host_->RemoveChildViewT(spaces_view_.ExtractAsDangling());
    }
  }
  if (agent_stage_) {
    if (window_host_ && agent_stage_->parent() == window_host_) {
      window_host_->RemoveChildViewT(agent_stage_.ExtractAsDangling());
    }
  }
  window_host_ = nullptr;
  spaces_contents_.reset();
  SpaceService::GetInstance()->OnOverlayDestroyed(this);
}

BrowserWindowInterface* SpaceOverlayView::ResolveBrowser() const {
  if (browser_) {
    return browser_;
  }
  if (Space* space = SpaceService::GetInstance()->FindSpace(space_id_)) {
    return space->browser();
  }
  return nullptr;
}

void SpaceOverlayView::EnsureAgentStageAttached() {
  if (agent_stage_ && global_spaces_button_) {
    return;
  }
  views::View* host =
      (GetWidget() && GetWidget()->GetContentsView())
          ? GetWidget()->GetContentsView()
          : nullptr;
  if (!host) {
    return;
  }
  if (window_host_ != host) {
    window_host_observation_.Reset();
    window_host_ = host;
    window_host_observation_.Observe(host);
  }
  if (!agent_stage_) {
    agent_stage_ = host->AddChildView(std::make_unique<FullWindowAgentStage>(
        base::BindRepeating(&SpaceOverlayView::OnTakeOverPressed,
                            base::Unretained(this)),
        base::BindRepeating(&SpaceOverlayView::OnStopPressed,
                            base::Unretained(this))));
  }
  if (!global_spaces_button_) {
    if (BrowserWindowInterface* browser = ResolveBrowser()) {
      auto btn = CreateGlobalSpacesButton(browser);
      btn->SetProperty(views::kViewIgnoredByLayoutKey, true);
      global_spaces_button_ = host->AddChildView(std::move(btn));
    }
  }
  SyncFullWindowLayers();
}

void SpaceOverlayView::RefreshFromSpace(const Space& space) {
  space_id_ = space.id();
  EnsureAgentStageAttached();
  if (agent_stage_) {
    agent_stage_->RefreshFromSpace(space);
    SyncFullWindowLayers();
  }
  SyncKeyboardLock();
}

void SpaceOverlayView::ShowSpacesManager() {
  BrowserWindowInterface* browser = ResolveBrowser();
  if (!browser) {
    return;
  }
  EnsureAgentStageAttached();
  if (!spaces_view_) {
    Profile* profile = browser->GetProfile();
    if (!profile) {
      return;
    }
    views::View* host =
        window_host_
            ? window_host_.get()
            : ((GetWidget() && GetWidget()->GetContentsView())
                   ? GetWidget()->GetContentsView()
                   : nullptr);
    if (!host) {
      return;
    }
    if (window_host_ != host) {
      window_host_observation_.Reset();
      window_host_ = host;
      window_host_observation_.Observe(host);
    }
    content::WebContents::CreateParams params(profile);
    params.initially_hidden = false;
    spaces_page_delegate_ = std::make_unique<SpacesPageDelegate>(this);
    spaces_contents_ = content::WebContents::Create(params);
    spaces_contents_->SetDelegate(spaces_page_delegate_.get());
    // 顶栏 -webkit-app-region: drag 才能变成窗口拖拽，而不是点在网页上。
    spaces_contents_->SetSupportsDraggableRegions(true);
    webui::SetBrowserWindowInterface(spaces_contents_.get(), browser);
    auto web_view = std::make_unique<views::WebView>(profile);
    web_view->SetWebContents(spaces_contents_.get());
    web_view->SetPaintToLayer();
    web_view->layer()->SetFillsBoundsOpaquely(false);
    web_view->layer()->SetOpacity(0.f);
    web_view->SetVisible(false);
    web_view->SetProperty(views::kViewIgnoredByLayoutKey, true);
    spaces_view_ = host->AddChildView(std::move(web_view));
    spaces_contents_->GetController().LoadURL(
        GURL("chrome://browseokay-spaces/"), content::Referrer(),
        ui::PAGE_TRANSITION_AUTO_TOPLEVEL, std::string());
  }
  show_spaces_manager_ = true;
  ++spaces_anim_gen_;
  spaces_view_->SetVisible(true);
  SyncFullWindowLayers();
  if (spaces_view_->layer()) {
    spaces_view_->layer()->SetOpacity(0.f);
    ui::ScopedLayerAnimationSettings anim(
        spaces_view_->layer()->GetAnimator());
    anim.SetTransitionDuration(base::Milliseconds(130));
    anim.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
    spaces_view_->layer()->SetOpacity(1.f);
  }
  FocusSpacesWebContents();
  NotifyOverviewShown();
  SyncKeyboardLock();
  // Re-assert focus after the layer fade-in / Cocoa window activation tick
  // settles so arrow keys & 1-9 work immediately from the very first keypress.
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<SpaceOverlayView> self) {
            if (self && self->show_spaces_manager_) {
              self->FocusSpacesWebContents();
            }
          },
          weak_factory_.GetWeakPtr()),
      base::Milliseconds(50));
}

void SpaceOverlayView::FocusSpacesWebContents() {
  if (!show_spaces_manager_ || !spaces_view_) {
    return;
  }
  spaces_view_->RequestFocus();
  if (spaces_contents_) {
    spaces_contents_->Focus();
    if (content::RenderWidgetHostView* rwhv =
            spaces_contents_->GetRenderWidgetHostView()) {
      rwhv->Focus();
    }
  }
}

void SpaceOverlayView::NotifyOverviewShown() {
  if (!show_spaces_manager_ || !spaces_contents_ ||
      spaces_contents_->GetLastCommittedURL().host() !=
          "browseokay-spaces") {
    return;
  }
  if (content::WebUI* web_ui = spaces_contents_->GetWebUI()) {
    web_ui->CallJavascriptFunctionUnsafe("window.onSpacesOverviewShown");
  }
}

void SpaceOverlayView::DispatchOverviewCommand(const std::string& command,
                                               int arg) {
  if (!show_spaces_manager_ || !spaces_contents_ ||
      spaces_contents_->GetLastCommittedURL().host() !=
          "browseokay-spaces") {
    return;
  }
  if (content::WebUI* web_ui = spaces_contents_->GetWebUI()) {
    web_ui->CallJavascriptFunctionUnsafe(
        "window.handleSpacesCommand", base::Value(command), base::Value(arg));
  }
}

void SpaceOverlayView::HideSpacesManager(bool animate) {
  const bool was_open = show_spaces_manager_;
  show_spaces_manager_ = false;
  const uint64_t gen = ++spaces_anim_gen_;
  if (spaces_view_) {
    if (animate && was_open && spaces_view_->layer() &&
        spaces_view_->GetVisible()) {
      {
        ui::ScopedLayerAnimationSettings anim(
            spaces_view_->layer()->GetAnimator());
        anim.SetTransitionDuration(base::Milliseconds(110));
        anim.SetTweenType(gfx::Tween::EASE_OUT);
        spaces_view_->layer()->SetOpacity(0.f);
      }
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(
              [](base::WeakPtr<SpaceOverlayView> self, uint64_t expected_gen) {
                if (!self || self->spaces_anim_gen_ != expected_gen ||
                    self->show_spaces_manager_) {
                  return;
                }
                if (self->spaces_view_) {
                  self->spaces_view_->SetVisible(false);
                }
              },
              weak_factory_.GetWeakPtr(), gen),
          base::Milliseconds(115));
    } else {
      if (spaces_view_->layer()) {
        spaces_view_->layer()->GetAnimator()->AbortAllAnimations();
        spaces_view_->layer()->SetOpacity(0.f);
      }
      spaces_view_->SetVisible(false);
    }
  }
  if (!was_open) {
    return;
  }
  if (animate) {
    if (Space* space = SpaceService::GetInstance()->FindSpace(space_id_)) {
      if (content::WebContents* contents = space->ActiveWebContents()) {
        contents->Focus();
      }
    }
  }
  SyncKeyboardLock();
}

gfx::PointF SpaceOverlayView::ContentToStagePoint(double x, double y) const {
  if (!agent_stage_) {
    return gfx::PointF(static_cast<float>(x), static_cast<float>(y));
  }
  gfx::Point pt(static_cast<int>(std::lround(x)),
                static_cast<int>(std::lround(y)));
  views::View::ConvertPointToTarget(this, agent_stage_.get(), &pt);
  return gfx::PointF(static_cast<float>(pt.x()), static_cast<float>(pt.y()));
}

void SpaceOverlayView::ShowMouseHighlight(double x,
                                          double y,
                                          const std::string& label) {
  EnsureAgentStageAttached();
  if (agent_stage_) {
    const gfx::PointF p = ContentToStagePoint(x, y);
    agent_stage_->ShowAction(p.x(), p.y(), label, /*ripple=*/true);
  }
}

void SpaceOverlayView::ShowAgentGesture(const std::string& type,
                                        const std::string& label,
                                        std::optional<double> x,
                                        std::optional<double> y) {
  EnsureAgentStageAttached();
  if (!agent_stage_) {
    return;
  }
  std::optional<double> sx;
  std::optional<double> sy;
  if (x.has_value() && y.has_value()) {
    const gfx::PointF p = ContentToStagePoint(*x, *y);
    sx = p.x();
    sy = p.y();
  }
  const bool ripple = (type == "press");
  agent_stage_->ShowAction(sx, sy, DefaultLabelForGesture(type, label), ripple);
}

void SpaceOverlayView::ViewHierarchyChanged(
    const views::ViewHierarchyChangedDetails& details) {
  if (details.child != this) {
    return;
  }
  if (details.is_add && parent()) {
    parent_observation_.Observe(parent());
    SyncBoundsToParent();
    EnsureAgentStageAttached();
    if (Space* space = SpaceService::GetInstance()->FindSpace(space_id_)) {
      RefreshFromSpace(*space);
    }
  } else if (!details.is_add) {
    parent_observation_.Reset();
  }
}

void SpaceOverlayView::OnViewBoundsChanged(views::View* observed_view) {
  if (observed_view == parent()) {
    SyncBoundsToParent();
  } else if (observed_view == window_host_) {
    SyncFullWindowLayers();
  }
}

void SpaceOverlayView::OnViewIsDeleting(views::View* observed_view) {
  if (observed_view == parent()) {
    parent_observation_.Reset();
  } else if (observed_view == window_host_) {
    if (locked_window_) {
      SetAgentKeyboardLockForWindow(locked_window_, false, {});
      locked_window_ = gfx::NativeWindow();
    }
    window_host_observation_.Reset();
    window_host_ = nullptr;
    agent_stage_ = nullptr;
    spaces_view_ = nullptr;
    global_spaces_button_ = nullptr;
  }
}

void SpaceOverlayView::SyncBoundsToParent() {
  if (!parent()) {
    return;
  }
  SetBoundsRect(parent()->GetLocalBounds());
}

void SpaceOverlayView::SyncFullWindowLayers() {
  if (!window_host_) {
    return;
  }
  const gfx::Rect full = window_host_->GetLocalBounds();
  if (agent_stage_ && agent_stage_->parent() == window_host_) {
    window_host_->ReorderChildView(agent_stage_,
                                   window_host_->children().size());
    agent_stage_->SetBoundsRect(full);
  }
  if (spaces_view_ && spaces_view_->parent() == window_host_) {
    window_host_->ReorderChildView(spaces_view_,
                                   window_host_->children().size());
    spaces_view_->SetBoundsRect(full);
  }
  // Single global top-right Spaces/Task-count button sits ALWAYS on top of
  // both |agent_stage_| and |spaces_view_|, aligned with macOS traffic lights
  // (centerY = 21px, right = 10px) — zero duplicate button, zero overlap!
  if (global_spaces_button_ &&
      global_spaces_button_->parent() == window_host_) {
    window_host_->ReorderChildView(global_spaces_button_,
                                   window_host_->children().size());
    constexpr int kBtnSize = 32;
    global_spaces_button_->SetBounds(std::max(0, full.right() - kBtnSize - 8),
                                     5, kBtnSize, kBtnSize);
  }
}

std::optional<bool> SpaceOverlayView::HeaderDragAtScreenPoint(
    const gfx::Point& screen_point) const {
  if (global_spaces_button_ && global_spaces_button_->GetVisible()) {
    gfx::Point in_button = screen_point;
    views::View::ConvertPointFromScreen(global_spaces_button_, &in_button);
    if (global_spaces_button_->HitTestPoint(in_button)) {
      return false;
    }
  }
  if (!show_spaces_manager_ || !header_drag_region_set_ || !spaces_view_) {
    return std::nullopt;
  }
  gfx::Point local = screen_point;
  views::View::ConvertPointFromScreen(spaces_view_, &local);
  // 只接管顶栏这一条。网格、账号菜单、底部提示保持可点。
  constexpr int kHeaderBand = 48;
  if (!spaces_view_->GetLocalBounds().Contains(local) || local.y() < 0 ||
      local.y() >= kHeaderBand) {
    return std::nullopt;
  }
  // 左侧交通灯沿用系统命中，不改成拖拽。
  constexpr int kTrafficLightColumn = 78;
  if (local.x() < kTrafficLightColumn) {
    return std::nullopt;
  }
  return header_drag_region_.contains(local.x(), local.y());
}

void SpaceOverlayView::SetHeaderDragRegion(SkRegion region) {
  header_drag_region_ = std::move(region);
  header_drag_region_set_ = true;
}

std::optional<bool> SpacesHeaderDragDecision(BrowserWindowInterface* browser,
                                             const gfx::Point& screen_point) {
  if (!browser) {
    return std::nullopt;
  }
  SpaceOverlayView* overlay =
      SpaceService::GetInstance()->FindOverlayForBrowser(browser);
  if (!overlay) {
    return std::nullopt;
  }
  return overlay->HeaderDragAtScreenPoint(screen_point);
}

void SpaceOverlayView::OnVisualPrefChanged() {
  if (agent_stage_) {
    agent_stage_->RefreshPrefs();
  }
}

void SpaceOverlayView::TriggerLockNudge() {
  if (agent_stage_) {
    agent_stage_->TriggerLockNudge();
  }
}

void SpaceOverlayView::SyncKeyboardLock() {
  const bool should_lock =
      agent_stage_ && agent_stage_->IsAgentDriving() && !show_spaces_manager_;
  gfx::NativeWindow win =
      GetWidget() ? GetWidget()->GetNativeWindow() : gfx::NativeWindow();
  if (locked_window_ && (!should_lock || locked_window_ != win)) {
    SetAgentKeyboardLockForWindow(locked_window_, false, {});
    locked_window_ = gfx::NativeWindow();
  }
  if (should_lock && win) {
    locked_window_ = win;
    SetAgentKeyboardLockForWindow(
        win, true,
        base::BindRepeating(&SpaceOverlayView::TriggerLockNudge,
                            weak_factory_.GetWeakPtr()));
  }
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
