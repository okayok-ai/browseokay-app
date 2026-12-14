// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_overlay_view.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "build/build_config.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_filter.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_recorder.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/keyline_icons.h"
#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"
#include "chrome/browser/browseokay/ui/space_overview_view.h"
#include "chrome/browser/browseokay/ui/space_window_mac.h"
#include "chrome/browser/browseokay/ui/task_status_ring_view.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "chrome/grit/generated_resources.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/web_ui.h"
#include "content/public/common/referrer.h"
#include "third_party/skia/include/core/SkClipOp.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/page_transition_types.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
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
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_elider.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_targeter.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/client_view.h"

namespace browseokay {
namespace {

gfx::Transform MakeCenteredScale(const gfx::Size& size, float scale) {
  gfx::Transform t;
  if (size.IsEmpty() || std::abs(scale - 1.f) < 1e-4f) {
    return t;
  }
  const float cx = size.width() * 0.5f;
  const float cy = size.height() * 0.5f;
  t.Translate(cx, cy);
  t.Scale(scale, scale);
  t.Translate(-cx, -cy);
  return t;
}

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
    const SkVector sheet_radii[4] = {
        {10.f, 10.f}, {10.f, 10.f}, {10.f, 10.f}, {10.f, 10.f}};
    const SkRRect sheet_rrect = SkRRect::MakeRectRadii(full, sheet_radii);
    cc::PaintCanvas* sk = canvas->sk_canvas();

    if (show_glass) {
      gfx::ScopedCanvas scoped_clip(canvas);
      sk->clipRRect(sheet_rrect, /*doAntiAlias=*/true);

      // --- Layer 1: Continuous shimmering dot matrix inside full sheet ----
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

      // --- Layer 2: Wide, even, fluid atmospheric gradient ------------------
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
      sk->drawRRect(sheet_rrect, soft_halo);

      cc::PaintFlags stage_rim;
      stage_rim.setAntiAlias(true);
      stage_rim.setStyle(cc::PaintFlags::kStroke_Style);
      stage_rim.setStrokeWidth(1.5f);
      stage_rim.setColor(SkColorSetARGB(0x52, 0x38, 0xBD, 0xF8));
      sk->drawRRect(
          SkRRect::MakeRectRadii(full.makeInset(0.75f, 0.75f), sheet_radii),
          stage_rim);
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
#if BUILDFLAG(IS_MAC)
      if (gfx::Rect(0, 0, 76, 40).Contains(rect)) {
        return false;
      }
#endif
      return GetLocalBounds().Intersects(rect);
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

class SpacesCleanButton : public views::Button {
  METADATA_HEADER(SpacesCleanButton, views::Button)

 public:
  SpacesCleanButton(PressedCallback callback,
                    base::RepeatingCallback<void(bool)> on_hover,
                    base::RepeatingClosure on_bounds_changed)
      : views::Button(std::move(callback)),
        on_hover_(std::move(on_hover)),
        on_bounds_changed_(std::move(on_bounds_changed)) {
    SetFocusBehavior(views::View::FocusBehavior::ACCESSIBLE_ONLY);
    SetAnimateOnStateChange(true);
    SetPreferredSize(gfx::Size(kCollapsedWidth, kHeight));
    SetTooltipText(u"关闭未固定的普通空间，保留当前空间、固定空间和任务空间");
    hover_anim_.SetSlideDuration(base::Milliseconds(140));
    hover_anim_.SetTweenType(gfx::Tween::EASE_OUT);
  }
  ~SpacesCleanButton() override { hover_anim_.Stop(); }

  int GetAnimatedWidth() const {
    return kCollapsedWidth +
           static_cast<int>(std::lround((kExpandedWidth - kCollapsedWidth) *
                                        hover_anim_.GetCurrentValue()));
  }

  void SetIconColor(SkColor enabled_color, SkColor disabled_color) {
    if (enabled_color_ == enabled_color &&
        disabled_color_ == disabled_color) {
      return;
    }
    enabled_color_ = enabled_color;
    disabled_color_ = disabled_color;
    SchedulePaint();
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    views::Button::OnMouseEntered(event);
    if (GetEnabled()) {
      hover_anim_.Show();
      if (on_hover_) {
        on_hover_.Run(true);
      }
    }
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    views::Button::OnMouseExited(event);
    hover_anim_.Hide();
    if (on_hover_) {
      on_hover_.Run(false);
    }
  }

  void AnimationProgressed(const gfx::Animation* animation) override {
    views::Button::AnimationProgressed(animation);
    if (animation == &hover_anim_) {
      if (on_bounds_changed_) {
        on_bounds_changed_.Run();
      }
      SchedulePaint();
    }
  }

  void AnimationEnded(const gfx::Animation* animation) override {
    views::Button::AnimationEnded(animation);
    if (animation == &hover_anim_) {
      if (on_bounds_changed_) {
        on_bounds_changed_.Run();
      }
      SchedulePaint();
    }
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const gfx::RectF r(GetLocalBounds());
    const double t = hover_anim_.GetCurrentValue();
    const bool pressed = GetState() == STATE_PRESSED;
    if (GetEnabled() && (t > 0.01 || pressed)) {
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      const U8CPU alpha =
          pressed ? 0x1E
                  : static_cast<U8CPU>(std::lround(0x14 * std::clamp(t, 0.0, 1.0)));
      bg.setColor(SkColorSetA(enabled_color_, alpha));
      canvas->DrawRoundRect(r, kHeight * 0.5f, bg);
    }
    const SkColor color = GetEnabled() ? enabled_color_ : disabled_color_;
    DrawKeylineIcon(canvas, gfx::PointF(13.f, r.height() * 0.5f),
                    KeylineIcon::kBroom, 14.5f, color, 2.0f);
    if (t > 0.08 && width() > kCollapsedWidth + 8) {
      const U8CPU text_alpha = static_cast<U8CPU>(
          std::lround(0xE8 * std::clamp(t, 0.0, 1.0)));
      const gfx::FontList font({"PingFang SC", "SF Pro Text", "Helvetica Neue"},
                               gfx::Font::NORMAL, 12,
                               gfx::Font::Weight::MEDIUM);
      canvas->DrawStringRectWithFlags(
          u"清理", font, SkColorSetA(enabled_color_, text_alpha),
          gfx::Rect(24, 0, std::max(0, width() - 30), height()),
          gfx::Canvas::TEXT_ALIGN_LEFT | gfx::Canvas::NO_SUBPIXEL_RENDERING);
    }
  }

 private:
  static constexpr int kCollapsedWidth = 26;
  static constexpr int kExpandedWidth = 64;
  static constexpr int kHeight = 26;

  base::RepeatingCallback<void(bool)> on_hover_;
  base::RepeatingClosure on_bounds_changed_;
  gfx::SlideAnimation hover_anim_{this};
  SkColor enabled_color_ = SkColorSetRGB(0x47, 0x55, 0x69);
  SkColor disabled_color_ = SkColorSetARGB(0x4A, 0x47, 0x55, 0x69);
};

BEGIN_METADATA(SpacesCleanButton)
END_METADATA

// Native L1 header content shown centered in the top 42px strip while
// Spaces Overview is active: "<N> Space(s)  [broom]". Non-button parts pass
// through natively so L1 remains 100% OS-draggable.
class SpaceOverlayView::SpacesHeaderView : public views::View {
  METADATA_HEADER(SpacesHeaderView, views::View)

 public:
  SpacesHeaderView(BrowserWindowInterface* browser,
                   base::RepeatingCallback<void(bool)> on_clean_hover)
      : browser_(browser), on_clean_hover_(std::move(on_clean_hover)) {
    SetVisible(false);
    SetProperty(views::kViewIgnoredByLayoutKey, true);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);

    auto label = std::make_unique<views::Label>(
        u"1 Space",
        views::Label::CustomFont{gfx::FontList(
            {"PingFang SC", "SF Pro Text", "Helvetica Neue"},
            gfx::Font::NORMAL, 13, gfx::Font::Weight::MEDIUM)});
    label->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    label->SetAutoColorReadabilityEnabled(false);
    label->SetSkipSubpixelRenderingOpacityCheck(true);
    count_label_ = AddChildView(std::move(label));

    clean_btn_ = AddChildView(std::make_unique<SpacesCleanButton>(
        base::BindRepeating(&SpacesHeaderView::OnCleanPressed,
                            base::Unretained(this)),
        base::BindRepeating(&SpacesHeaderView::OnCleanHoverChanged,
                            base::Unretained(this)),
        base::BindRepeating(&SpacesHeaderView::OnCleanBoundsChanged,
                            base::Unretained(this))));

    subscription_ = SpaceService::GetInstance()->RegisterSpacesChangedCallback(
        base::BindRepeating(&SpacesHeaderView::SyncFromSpaces,
                            base::Unretained(this)));
    SyncFromSpaces();
  }

  ~SpacesHeaderView() override = default;

  void AddedToWidget() override {
    views::View::AddedToWidget();
    if (views::Widget* widget = GetWidget()) {
      paint_as_active_subscription_ =
          widget->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
              &SpacesHeaderView::SyncColors, base::Unretained(this)));
    }
    SyncColors();
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    SyncColors();
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int label_w = count_label_ ? count_label_->GetPreferredSize().width()
                                     : 52;
    return gfx::Size(label_w + 148, 32);
  }

  void Layout(PassKey) override {
    const int label_w =
        count_label_ ? count_label_->GetPreferredSize().width() : 0;
    const int clean_w =
        (clean_btn_ && clean_btn_->GetVisible()) ? clean_btn_->GetAnimatedWidth() : 0;
    const int clamped_label_w = std::min(label_w, std::max(0, width()));
    const int label_x =
        std::clamp((width() - clamped_label_w) / 2, 0,
                   std::max(0, width() - clamped_label_w - (clean_w > 0 ? clean_w + 6 : 0)));
    if (count_label_) {
      count_label_->SetBounds(label_x, 0, clamped_label_w, height());
    }
    if (clean_btn_) {
      clean_btn_->SetBounds(label_x + clamped_label_w + 6, (height() - 26) / 2,
                            clean_w, 26);
    }
  }

  bool HitTestInteractive(const gfx::Point& screen_point) const {
    if (!GetVisible() || !clean_btn_ || !clean_btn_->GetVisible() ||
        !clean_btn_->GetEnabled()) {
      return false;
    }
    gfx::Point pt = screen_point;
    views::View::ConvertPointFromScreen(clean_btn_, &pt);
    return clean_btn_->HitTestPoint(pt);
  }

  void SyncFromSpaces() {
    std::string profile_id = "Default";
    if (browser_ && browser_->GetProfile()) {
      profile_id = browser_->GetProfile()
                       ->GetOriginalProfile()
                       ->GetPath()
                       .BaseName()
                       .AsUTF8Unsafe();
    }
    const Space* current =
        browser_ ? SpaceService::GetInstance()->FindSpaceByBrowser(browser_)
                 : nullptr;
    const int current_id = current ? current->id() : 0;
    const auto snapshots =
        SpaceService::GetInstance()->SpaceCardSnapshotsForProfile(profile_id);
    const size_t total = snapshots.size();
    size_t cleanable = 0;
    for (const SpaceCardSnapshot& card : snapshots) {
      if (card.ownership == "user" && !card.pinned && card.id != current_id) {
        ++cleanable;
      }
    }
    if (count_label_) {
      count_label_->SetText(base::NumberToString16(total) +
                            (total == 1 ? u" Space" : u" Spaces"));
    }
    if (clean_btn_) {
      const bool show_clean = cleanable > 0;
      clean_btn_->SetVisible(show_clean);
      clean_btn_->SetEnabled(show_clean);
      if (!show_clean && on_clean_hover_) {
        on_clean_hover_.Run(false);
      }
    }
    InvalidateLayout();
    DeprecatedLayoutImmediately();
  }

 private:
  void OnCleanPressed() {
    if (on_clean_hover_) {
      on_clean_hover_.Run(false);
    }
    SpaceService::GetInstance()->CloseSpaces(/*task_only=*/false, browser_);
  }

  void OnCleanHoverChanged(bool hovered) {
    if (on_clean_hover_) {
      on_clean_hover_.Run(hovered);
    }
  }

  void OnCleanBoundsChanged() {
    InvalidateLayout();
    DeprecatedLayoutImmediately();
  }

  void SyncColors() {
    const bool dark = GetNativeTheme() &&
                      GetNativeTheme()->preferred_color_scheme() ==
                          ui::NativeTheme::PreferredColorScheme::kDark;
    SkColor fg = dark ? SkColorSetRGB(0xE2, 0xE8, 0xF0)
                      : SkColorSetRGB(0x33, 0x41, 0x55);
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      const bool active = !GetWidget() || GetWidget()->ShouldPaintAsActive();
      fg = cp->GetColor(active ? kColorTabSearchButtonCRForegroundFrameActive
                               : kColorTabSearchButtonCRForegroundFrameInactive);
    }
    if (count_label_) {
      count_label_->SetEnabledColor(SkColorSetA(fg, 0x9C));
    }
    if (clean_btn_) {
      clean_btn_->SetIconColor(SkColorSetA(fg, 0xC4), SkColorSetA(fg, 0x48));
    }
  }

  raw_ptr<BrowserWindowInterface> browser_;
  base::RepeatingCallback<void(bool)> on_clean_hover_;
  raw_ptr<views::Label> count_label_ = nullptr;
  raw_ptr<SpacesCleanButton> clean_btn_ = nullptr;
  base::CallbackListSubscription subscription_;
  base::CallbackListSubscription paint_as_active_subscription_;
};

BEGIN_METADATA(SpaceOverlayView, SpacesHeaderView)
END_METADATA

// L2 middle-stage rounded card wrapping `spaces_view_` inside the unified
// L0 window frame (`kColorFrameActive`/`Inactive`), matching `GlobalAgentPanelView`.
class SpaceOverlayView::SpacesStageCardView : public views::View {
  METADATA_HEADER(SpacesStageCardView, views::View)

 public:
  explicit SpacesStageCardView(std::unique_ptr<views::WebView> web_view) {
    SetVisible(false);
    SetProperty(views::kViewIgnoredByLayoutKey, true);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetOpacity(0.f);

    if (web_view) {
      web_view->SetPaintToLayer();
      web_view->layer()->SetFillsBoundsOpaquely(false);
      web_view->layer()->SetRoundedCornerRadius(
          gfx::RoundedCornersF(kCardCornerRadius - 1.f));
      web_view->layer()->SetIsFastRoundedCorner(true);
      web_view_ = AddChildView(std::move(web_view));
    }
  }

  ~SpacesStageCardView() override = default;

  views::WebView* web_view() { return web_view_; }

  void SetDockedRightWidth(int docked_w) {
    const gfx::Insets next =
        gfx::Insets::TLBR(0, 6, 6, std::max(0, 6 - docked_w));
    if (card_insets_ == next) {
      return;
    }
    card_insets_ = next;
    DeprecatedLayoutImmediately();
    SchedulePaint();
  }

  void AddedToWidget() override {
    views::View::AddedToWidget();
    if (views::Widget* widget = GetWidget()) {
      paint_as_active_subscription_ =
          widget->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
              &views::View::SchedulePaint, base::Unretained(this)));
    }
  }

  void Layout(PassKey) override {
    const gfx::Rect card(
        card_insets_.left(), card_insets_.top(),
        std::max(0, width() - card_insets_.width()),
        std::max(0, height() - card_insets_.height()));
    if (web_view_) {
      gfx::Rect body = card;
      body.Inset(1);
      web_view_->SetBoundsRect(body);
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    const bool active = !GetWidget() || GetWidget()->ShouldPaintAsActive();
    const bool dark = GetNativeTheme() &&
                      GetNativeTheme()->preferred_color_scheme() ==
                          ui::NativeTheme::PreferredColorScheme::kDark;
    if (cp) {
      canvas->FillRect(
          GetLocalBounds(),
          cp->GetColor(active ? ui::kColorFrameActive
                              : ui::kColorFrameInactive));
    } else {
      canvas->FillRect(GetLocalBounds(),
                       dark ? SkColorSetRGB(0x1E, 0x22, 0x2A)
                            : SkColorSetRGB(0xD3, 0xE3, 0xFD));
    }

    const gfx::RectF card(
        static_cast<float>(card_insets_.left()),
        static_cast<float>(card_insets_.top()),
        static_cast<float>(std::max(0, width() - card_insets_.width())),
        static_cast<float>(std::max(0, height() - card_insets_.height())));
    if (card.IsEmpty()) {
      return;
    }

    SkColor bg = dark ? SkColorSetRGB(0x16, 0x18, 0x1D)
                      : SkColorSetRGB(0xFF, 0xFF, 0xFF);
    SkColor border = dark ? SkColorSetARGB(0x26, 0xFF, 0xFF, 0xFF)
                          : SkColorSetARGB(0x1F, 0x0F, 0x17, 0x2A);
    if (cp) {
      bg = cp->GetColor(kColorToolbar);
      SkColor text = cp->GetColor(kColorToolbarText);
      border = SkColorSetA(text, dark ? 0x28 : 0x1E);
    }

    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setColor(bg);
    canvas->DrawRoundRect(card, kCardCornerRadius, fill);

    gfx::RectF stroke_rect = card;
    stroke_rect.Inset(0.5f);
    cc::PaintFlags stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(cc::PaintFlags::kStroke_Style);
    stroke.setStrokeWidth(1.f);
    stroke.setColor(border);
    canvas->DrawRoundRect(stroke_rect, kCardCornerRadius, stroke);
  }

 private:
  static constexpr float kCardCornerRadius = 10.f;

  raw_ptr<views::WebView> web_view_ = nullptr;
  gfx::Insets card_insets_ = gfx::Insets::TLBR(0, 6, 6, 6);
  base::CallbackListSubscription paint_as_active_subscription_;
};

BEGIN_METADATA(SpaceOverlayView, SpacesStageCardView)
END_METADATA

class GlobalAgentResizeStrip : public views::View {
  METADATA_HEADER(GlobalAgentResizeStrip, views::View)

 public:
  GlobalAgentResizeStrip(base::RepeatingCallback<int()> get_width,
                         base::RepeatingCallback<void(int)> on_resize)
      : get_width_(std::move(get_width)), on_resize_(std::move(on_resize)) {}
  ~GlobalAgentResizeStrip() override = default;

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kColumnResize;
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsOnlyLeftMouseButton()) {
      return false;
    }
    gfx::Point pt = event.location();
    views::View::ConvertPointToScreen(this, &pt);
    start_x_ = pt.x();
    start_width_ = get_width_ ? get_width_.Run() : 420;
    return true;
  }

  bool OnMouseDragged(const ui::MouseEvent& event) override {
    gfx::Point pt = event.location();
    views::View::ConvertPointToScreen(this, &pt);
    const int delta = pt.x() - start_x_;
    if (on_resize_) {
      on_resize_.Run(start_width_ - delta);
    }
    return true;
  }

 private:
  base::RepeatingCallback<int()> get_width_;
  base::RepeatingCallback<void(int)> on_resize_;
  int start_x_ = 0;
  int start_width_ = 420;
};

BEGIN_METADATA(GlobalAgentResizeStrip)
END_METADATA

class SpaceOverlayView::GlobalAgentPanelView : public views::View {
  METADATA_HEADER(GlobalAgentPanelView, views::View)

 public:
  static constexpr int kMinWidth = 320;
  static constexpr int kMaxWidth = 680;
  static constexpr int kMinWindowWidthForDock = 960;

  GlobalAgentPanelView(Profile* profile,
                       base::RepeatingCallback<void(int)> on_resize)
      : profile_(profile),
        on_resize_(std::move(on_resize)) {
    SetVisible(false);
    SetProperty(views::kViewIgnoredByLayoutKey, true);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);

    resize_strip_ = AddChildView(std::make_unique<GlobalAgentResizeStrip>(
        base::BindRepeating(&views::View::width, base::Unretained(this)),
        on_resize_));
  }

  ~GlobalAgentPanelView() override = default;

  void EnsureBodyAttached() {
    if (body_view_ || !profile_) {
      return;
    }
    if (auto created = CreateGlobalAgentWebView(profile_)) {
      body_view_ = AddChildViewAt(std::move(created), 0);
      body_view_->SetPaintToLayer();
      body_view_->layer()->SetRoundedCornerRadius(
          gfx::RoundedCornersF(kCardCornerRadius - 1.f));
      body_view_->layer()->SetIsFastRoundedCorner(true);
      DeprecatedLayoutImmediately();
    }
  }

  void FocusBody() {
    if (!body_view_) {
      return;
    }
    body_view_->RequestFocus();
    if (auto* wv = views::AsViewClass<views::WebView>(body_view_)) {
      if (wv->web_contents()) {
        wv->web_contents()->Focus();
        if (content::RenderWidgetHostView* rwhv =
                wv->web_contents()->GetRenderWidgetHostView()) {
          rwhv->Focus();
        }
      }
    }
  }

  void SetOverlayMode(bool overlay) {
    if (overlay_mode_ == overlay) {
      return;
    }
    overlay_mode_ = overlay;
    DeprecatedLayoutImmediately();
    SchedulePaint();
  }

  bool ContainsFocus() const {
    const views::FocusManager* fm = GetFocusManager();
    if (fm && fm->GetFocusedView() && Contains(fm->GetFocusedView())) {
      return true;
    }
    if (auto* wv = views::AsViewClass<views::WebView>(body_view_)) {
      if (wv->web_contents()) {
        if (content::RenderWidgetHostView* rwhv =
                wv->web_contents()->GetRenderWidgetHostView();
            rwhv && rwhv->HasFocus()) {
          return true;
        }
      }
    }
    return false;
  }

  // views::View:
  void Layout(PassKey) override {
    const gfx::Insets card_insets = CardInsets();
    const gfx::Rect card(
        card_insets.left(), card_insets.top(),
        std::max(0, width() - card_insets.width()),
        std::max(0, height() - card_insets.height()));

    if (body_view_) {
      gfx::Rect body_rect = card;
      body_rect.Inset(1);
      body_view_->SetBoundsRect(body_rect);
    }
    if (resize_strip_) {
      resize_strip_->SetBounds(0, card.y() + 8, 8, std::max(0, card.height() - 16));
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::Insets card_insets = CardInsets();
    const gfx::RectF card(
        static_cast<float>(card_insets.left()),
        static_cast<float>(card_insets.top()),
        static_cast<float>(std::max(0, width() - card_insets.width())),
        static_cast<float>(std::max(0, height() - card_insets.height())));
    if (card.IsEmpty()) {
      return;
    }
    const bool dark = GetNativeTheme() &&
                      GetNativeTheme()->preferred_color_scheme() ==
                          ui::NativeTheme::PreferredColorScheme::kDark;
    SkColor bg = dark ? SkColorSetRGB(0x16, 0x18, 0x1D)
                      : SkColorSetRGB(0xFF, 0xFF, 0xFF);
    SkColor border = dark ? SkColorSetARGB(0x26, 0xFF, 0xFF, 0xFF)
                          : SkColorSetARGB(0x1F, 0x0F, 0x17, 0x2A);
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      bg = cp->GetColor(kColorToolbar);
      SkColor text = cp->GetColor(kColorToolbarText);
      border = SkColorSetA(text, dark ? 0x28 : 0x1E);
    }

    if (overlay_mode_) {
      cc::PaintFlags shadow;
      shadow.setAntiAlias(true);
      shadow.setStyle(cc::PaintFlags::kFill_Style);
      shadow.setColor(SkColorSetARGB(dark ? 0x58 : 0x26, 0x00, 0x00, 0x00));
      gfx::RectF sr = card;
      sr.Outset(1.f);
      canvas->DrawRoundRect(sr, kCardCornerRadius + 1.f, shadow);
    }

    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setColor(bg);
    canvas->DrawRoundRect(card, kCardCornerRadius, fill);

    gfx::RectF stroke_rect = card;
    stroke_rect.Inset(0.5f);
    cc::PaintFlags stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(cc::PaintFlags::kStroke_Style);
    stroke.setStrokeWidth(1.f);
    stroke.setColor(border);
    canvas->DrawRoundRect(stroke_rect, kCardCornerRadius, stroke);
  }

 private:
  static constexpr float kCardCornerRadius = 10.f;

  gfx::Insets CardInsets() const {
    return overlay_mode_ ? gfx::Insets::TLBR(4, 6, 6, 6)
                         : gfx::Insets::TLBR(0, 6, 6, 6);
  }

  raw_ptr<Profile> profile_;
  base::RepeatingCallback<void(int)> on_resize_;
  raw_ptr<views::View> body_view_ = nullptr;
  raw_ptr<GlobalAgentResizeStrip> resize_strip_ = nullptr;
  bool overlay_mode_ = false;
};

BEGIN_METADATA(SpaceOverlayView, GlobalAgentPanelView)
END_METADATA

SpaceOverlayView::SpaceOverlayView(int space_id,
                                   BrowserWindowInterface* browser)
    : space_id_(space_id), browser_(browser) {
  SetCanProcessEventsWithinSubtree(false);
  agent_panel_anim_.SetSlideDuration(base::Milliseconds(220));
  agent_panel_anim_.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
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
  agent_panel_anim_.Stop();
  if (observed_tab_strip_model_) {
    observed_tab_strip_model_->RemoveObserver(this);
    observed_tab_strip_model_ = nullptr;
  }
  if (locked_window_) {
    SetAgentKeyboardLockForWindow(locked_window_, false, {});
    locked_window_ = gfx::NativeWindow();
  }
  window_host_observation_.Reset();
  if (global_agent_button_) {
    if (window_host_ && global_agent_button_->parent() == window_host_) {
      window_host_->RemoveChildViewT(global_agent_button_.ExtractAsDangling());
    }
  }
  if (global_spaces_button_) {
    if (window_host_ && global_spaces_button_->parent() == window_host_) {
      window_host_->RemoveChildViewT(global_spaces_button_.ExtractAsDangling());
    }
  }
  if (spaces_header_) {
    if (window_host_ && spaces_header_->parent() == window_host_) {
      window_host_->RemoveChildViewT(spaces_header_.ExtractAsDangling());
    }
  }
  if (spaces_contents_) {
    spaces_contents_->SetDelegate(nullptr);
  }
  if (spaces_view_) {
    spaces_view_->SetWebContents(nullptr);
    spaces_view_ = nullptr;
  }
  if (spaces_card_) {
    if (window_host_ && spaces_card_->parent() == window_host_) {
      window_host_->RemoveChildViewT(spaces_card_.ExtractAsDangling());
    }
  }
  if (agent_stage_) {
    if (window_host_ && agent_stage_->parent() == window_host_) {
      window_host_->RemoveChildViewT(agent_stage_.ExtractAsDangling());
    }
  }
  if (global_agent_panel_) {
    if (window_host_ && global_agent_panel_->parent() == window_host_) {
      window_host_->RemoveChildViewT(global_agent_panel_.ExtractAsDangling());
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
  if (BrowserWindowInterface* browser = ResolveBrowser();
      browser && !observed_tab_strip_model_) {
    if (TabStripModel* model = browser->GetTabStripModel()) {
      observed_tab_strip_model_ = model;
      observed_tab_strip_model_->AddObserver(this);
    }
  }
  if (agent_stage_ && global_agent_button_ && global_spaces_button_ &&
      global_agent_panel_ && spaces_header_) {
    return;
  }
  views::View* host =
      GetWidget() ? (GetWidget()->client_view()
                         ? static_cast<views::View*>(GetWidget()->client_view())
                         : GetWidget()->GetContentsView())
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
  if (!global_agent_button_) {
    if (BrowserWindowInterface* browser = ResolveBrowser()) {
      auto btn = CreateGlobalAgentButton(browser);
      btn->SetProperty(views::kViewIgnoredByLayoutKey, true);
      global_agent_button_ = host->AddChildView(std::move(btn));
    }
  }
  if (!global_spaces_button_) {
    if (BrowserWindowInterface* browser = ResolveBrowser()) {
      auto btn = CreateGlobalSpacesButton(browser);
      btn->SetProperty(views::kViewIgnoredByLayoutKey, true);
      global_spaces_button_ = host->AddChildView(std::move(btn));
    }
  }
  if (!spaces_header_) {
    if (BrowserWindowInterface* browser = ResolveBrowser()) {
      spaces_header_ = host->AddChildView(std::make_unique<SpacesHeaderView>(
          browser,
          base::BindRepeating(
              [](base::WeakPtr<SpaceOverlayView> self, bool hovered) {
                if (!self || !self->spaces_contents_ ||
                    self->spaces_contents_->GetLastCommittedURL().host() !=
                        "browseokay-spaces") {
                  return;
                }
                if (content::WebUI* web_ui = self->spaces_contents_->GetWebUI()) {
                  web_ui->CallJavascriptFunctionUnsafe(
                      "window.setCleanPreview", base::Value(hovered));
                }
              },
              weak_factory_.GetWeakPtr())));
    }
  }
  if (!global_agent_panel_) {
    if (BrowserWindowInterface* browser = ResolveBrowser()) {
      global_agent_panel_ =
          host->AddChildView(std::make_unique<GlobalAgentPanelView>(
              browser->GetProfile(),
              base::BindRepeating(
                  [](base::WeakPtr<SpaceOverlayView> self, int next_w) {
                    if (!self) {
                      return;
                    }
                    const int clamped = std::clamp(
                        next_w, GlobalAgentPanelView::kMinWidth,
                        GlobalAgentPanelView::kMaxWidth);
                    if (self->global_agent_panel_width_ != clamped) {
                      self->global_agent_panel_width_ = clamped;
                      InvalidateBrowserLayout(self->ResolveBrowser());
                      if (self->window_host_) {
                        self->window_host_->InvalidateLayout();
                      }
                      self->SyncFullWindowLayers();
                    }
                  },
                  weak_factory_.GetWeakPtr())));
    }
  }
  SyncFullWindowLayers();
  ScheduleSpacesPrewarm();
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

bool SpaceOverlayView::EnsureSpacesManagerCreated(bool initially_hidden) {
  if (spaces_card_) {
    return true;
  }
  BrowserWindowInterface* browser = ResolveBrowser();
  if (!browser) {
    return false;
  }
  Profile* profile = browser->GetProfile();
  if (!profile) {
    return false;
  }
  views::View* host =
      window_host_
          ? window_host_.get()
          : (GetWidget()
                 ? (GetWidget()->client_view()
                        ? static_cast<views::View*>(
                              GetWidget()->client_view())
                        : GetWidget()->GetContentsView())
                 : nullptr);
  if (!host) {
    return false;
  }
  if (window_host_ != host) {
    window_host_observation_.Reset();
    window_host_ = host;
    window_host_observation_.Observe(host);
  }
  content::WebContents::CreateParams params(profile);
  params.initially_hidden = initially_hidden;
  spaces_page_delegate_ = std::make_unique<SpacesPageDelegate>(this);
  spaces_contents_ = content::WebContents::Create(params);
  spaces_contents_->SetDelegate(spaces_page_delegate_.get());
  webui::SetBrowserWindowInterface(spaces_contents_.get(), browser);
  auto web_view = std::make_unique<views::WebView>(profile);
  web_view->SetWebContents(spaces_contents_.get());
  spaces_card_ =
      host->AddChildView(std::make_unique<SpacesStageCardView>(std::move(web_view)));
  spaces_view_ = spaces_card_->web_view();
  spaces_webui_ready_ = false;
  spaces_contents_->GetController().LoadURL(
      GURL("chrome://browseokay-spaces/"), content::Referrer(),
      ui::PAGE_TRANSITION_AUTO_TOPLEVEL, std::string());
  SyncFullWindowLayers();
  return true;
}

void SpaceOverlayView::ScheduleSpacesPrewarm() {
  if (spaces_prewarm_scheduled_ || spaces_card_ || !window_host_) {
    return;
  }
  spaces_prewarm_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<SpaceOverlayView> self) {
            if (self && !self->spaces_card_) {
              self->EnsureSpacesManagerCreated(/*initially_hidden=*/true);
            }
          },
          weak_factory_.GetWeakPtr()),
      base::Milliseconds(600));
}

void SpaceOverlayView::OnSpacesWebUIDisallowed() {
  spaces_webui_ready_ = false;
}

void SpaceOverlayView::OnSpacesWebUIReady() {
  spaces_webui_ready_ = true;
  if (!show_spaces_manager_ || spaces_revealed_) {
    return;
  }
  const uint64_t gen = spaces_anim_gen_;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<SpaceOverlayView> self, uint64_t expected_gen) {
            if (self && self->show_spaces_manager_ && !self->spaces_revealed_ &&
                self->spaces_anim_gen_ == expected_gen) {
              self->RevealSpacesManager(/*animate=*/true, /*was_open=*/false);
            }
          },
          weak_factory_.GetWeakPtr(), gen),
      base::Milliseconds(32));
}

void SpaceOverlayView::RevealSpacesManager(bool animate, bool was_open) {
  if (!show_spaces_manager_ || !spaces_card_) {
    return;
  }
  BrowserWindowInterface* browser = ResolveBrowser();
  if (!browser) {
    return;
  }
  spaces_revealed_ = true;
  NotifySpacesOverviewModeChanged(browser, true);
  if (spaces_header_) {
    spaces_header_->SyncFromSpaces();
    spaces_header_->SetVisible(true);
  }
  spaces_card_->SetVisible(true);
  SyncFullWindowLayers();
  if (spaces_card_->layer()) {
    spaces_card_->layer()->GetAnimator()->AbortAllAnimations();
    if (animate && !was_open) {
      spaces_card_->layer()->SetOpacity(0.f);
      if (spaces_view_ && spaces_view_->layer()) {
        spaces_view_->layer()->GetAnimator()->AbortAllAnimations();
        spaces_view_->layer()->SetTransform(
            MakeCenteredScale(spaces_view_->size(), 0.985f));
        ui::ScopedLayerAnimationSettings inner_anim(
            spaces_view_->layer()->GetAnimator());
        inner_anim.SetTransitionDuration(base::Milliseconds(180));
        inner_anim.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
        spaces_view_->layer()->SetTransform(gfx::Transform());
      }
      ui::ScopedLayerAnimationSettings anim(
          spaces_card_->layer()->GetAnimator());
      anim.SetTransitionDuration(base::Milliseconds(180));
      anim.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
      spaces_card_->layer()->SetOpacity(1.f);
    } else {
      spaces_card_->layer()->SetOpacity(1.f);
      if (spaces_view_ && spaces_view_->layer()) {
        spaces_view_->layer()->GetAnimator()->AbortAllAnimations();
        spaces_view_->layer()->SetTransform(gfx::Transform());
      }
    }
  }
  if (spaces_header_ && spaces_header_->layer()) {
    spaces_header_->layer()->GetAnimator()->AbortAllAnimations();
    if (animate && !was_open) {
      spaces_header_->layer()->SetOpacity(0.f);
      ui::ScopedLayerAnimationSettings anim(
          spaces_header_->layer()->GetAnimator());
      anim.SetTransitionDuration(base::Milliseconds(180));
      anim.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
      spaces_header_->layer()->SetOpacity(1.f);
    } else {
      spaces_header_->layer()->SetOpacity(1.f);
    }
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

void SpaceOverlayView::ShowSpacesManager() {
  BrowserWindowInterface* browser = ResolveBrowser();
  if (!browser) {
    return;
  }
  EnsureAgentStageAttached();
  if (!EnsureSpacesManagerCreated(/*initially_hidden=*/false)) {
    return;
  }
  const bool was_open = show_spaces_manager_ && spaces_revealed_;
  show_spaces_manager_ = true;
  ++spaces_anim_gen_;
  const bool ready =
      spaces_webui_ready_ && spaces_contents_ &&
      spaces_contents_->GetLastCommittedURL().host() == "browseokay-spaces";
  if (ready) {
    RevealSpacesManager(/*animate=*/true, was_open);
    return;
  }

  // First open raced ahead of prewarm completion: make WebView visible at 0
  // opacity so Chromium prioritizes first-frame rendering without flashing a
  // blank white card, then fade in once OnSpacesWebUIReady fires (or fallback).
  spaces_revealed_ = false;
  if (spaces_card_->layer()) {
    spaces_card_->layer()->GetAnimator()->AbortAllAnimations();
    spaces_card_->layer()->SetOpacity(0.f);
  }
  spaces_card_->SetVisible(true);
  SyncFullWindowLayers();

  const uint64_t gen = spaces_anim_gen_;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<SpaceOverlayView> self, uint64_t expected_gen) {
            if (self && self->show_spaces_manager_ && !self->spaces_revealed_ &&
                self->spaces_anim_gen_ == expected_gen) {
              self->RevealSpacesManager(/*animate=*/true, /*was_open=*/false);
            }
          },
          weak_factory_.GetWeakPtr(), gen),
      base::Milliseconds(1200));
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
    web_ui->CallJavascriptFunctionUnsafe("window.onSpacesOverviewShown",
                                         base::Value(space_id_));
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
  spaces_revealed_ = false;
  const uint64_t gen = ++spaces_anim_gen_;
  NotifySpacesOverviewModeChanged(ResolveBrowser(), false);
  if (spaces_card_) {
    if (animate && was_open && spaces_card_->layer() &&
        spaces_card_->GetVisible()) {
      if (spaces_view_ && spaces_view_->layer()) {
        ui::ScopedLayerAnimationSettings inner_anim(
            spaces_view_->layer()->GetAnimator());
        inner_anim.SetTransitionDuration(base::Milliseconds(140));
        inner_anim.SetTweenType(gfx::Tween::EASE_OUT);
        spaces_view_->layer()->SetTransform(
            MakeCenteredScale(spaces_view_->size(), 0.985f));
      }
      if (spaces_header_ && spaces_header_->layer()) {
        ui::ScopedLayerAnimationSettings hdr_anim(
            spaces_header_->layer()->GetAnimator());
        hdr_anim.SetTransitionDuration(base::Milliseconds(120));
        hdr_anim.SetTweenType(gfx::Tween::EASE_OUT);
        spaces_header_->layer()->SetOpacity(0.f);
      }
      {
        ui::ScopedLayerAnimationSettings anim(
            spaces_card_->layer()->GetAnimator());
        anim.SetTransitionDuration(base::Milliseconds(140));
        anim.SetTweenType(gfx::Tween::EASE_OUT);
        spaces_card_->layer()->SetOpacity(0.f);
      }
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(
              [](base::WeakPtr<SpaceOverlayView> self, uint64_t expected_gen) {
                if (!self || self->spaces_anim_gen_ != expected_gen ||
                    self->show_spaces_manager_) {
                  return;
                }
                if (self->spaces_view_ && self->spaces_view_->layer()) {
                  self->spaces_view_->layer()->SetTransform(gfx::Transform());
                }
                if (self->spaces_card_) {
                  self->spaces_card_->SetVisible(false);
                }
                if (self->spaces_header_) {
                  self->spaces_header_->SetVisible(false);
                }
              },
              weak_factory_.GetWeakPtr(), gen),
          base::Milliseconds(150));
    } else {
      if (spaces_card_->layer()) {
        spaces_card_->layer()->GetAnimator()->AbortAllAnimations();
        spaces_card_->layer()->SetOpacity(0.f);
      }
      if (spaces_view_ && spaces_view_->layer()) {
        spaces_view_->layer()->GetAnimator()->AbortAllAnimations();
        spaces_view_->layer()->SetTransform(gfx::Transform());
      }
      spaces_card_->SetVisible(false);
      if (spaces_header_) {
        if (spaces_header_->layer()) {
          spaces_header_->layer()->GetAnimator()->AbortAllAnimations();
          spaces_header_->layer()->SetOpacity(0.f);
        }
        spaces_header_->SetVisible(false);
      }
    }
  } else if (spaces_header_) {
    spaces_header_->SetVisible(false);
  }
  if (!was_open) {
    return;
  }
  SyncFullWindowLayers();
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
    SyncFullWindowLayers();
  } else if (observed_view == window_host_) {
    SyncFullWindowLayers();
  }
}

void SpaceOverlayView::OnViewIsDeleting(views::View* observed_view) {
  if (observed_view == parent()) {
    parent_observation_.Reset();
  } else if (observed_view == window_host_) {
    if (observed_tab_strip_model_) {
      observed_tab_strip_model_->RemoveObserver(this);
      observed_tab_strip_model_ = nullptr;
    }
    if (locked_window_) {
      SetAgentKeyboardLockForWindow(locked_window_, false, {});
      locked_window_ = gfx::NativeWindow();
    }
    window_host_observation_.Reset();
    window_host_ = nullptr;
    agent_stage_ = nullptr;
    spaces_view_ = nullptr;
    spaces_card_ = nullptr;
    spaces_header_ = nullptr;
    global_agent_button_ = nullptr;
    global_spaces_button_ = nullptr;
    global_agent_panel_ = nullptr;
  }
}

void SpaceOverlayView::OnTabStripModelChanged(
    TabStripModel* /*tab_strip_model*/,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (SpaceService::GetInstance()->is_swapping_stage()) {
    return;
  }
  if (show_spaces_manager_ &&
      change.type() == TabStripModelChange::kSelectionOnly &&
      selection.active_tab_changed() && selection.new_contents != nullptr) {
    HideSpacesManager(/*animate=*/true);
  }
}

int SpaceOverlayView::GetDockedAgentPanelWidth(int available_window_width) const {
  const double t = agent_panel_anim_.GetCurrentValue();
  if ((!show_global_agent_panel_ && t <= 0.001) ||
      available_window_width < GlobalAgentPanelView::kMinWindowWidthForDock) {
    return 0;
  }
  const int max_allowed = std::max(
      GlobalAgentPanelView::kMinWidth,
      std::min(GlobalAgentPanelView::kMaxWidth, available_window_width - 520));
  const int target_w = std::clamp(
      global_agent_panel_width_, GlobalAgentPanelView::kMinWidth, max_allowed);
  return static_cast<int>(std::lround(target_w * t));
}

void SpaceOverlayView::AnimationProgressed(const gfx::Animation* animation) {
  if (animation != &agent_panel_anim_) {
    return;
  }
  InvalidateBrowserLayout(ResolveBrowser());
  if (window_host_) {
    window_host_->InvalidateLayout();
  }
  SyncFullWindowLayers();
  ScheduleSpacesPrewarm();
}

void SpaceOverlayView::AnimationEnded(const gfx::Animation* animation) {
  if (animation != &agent_panel_anim_) {
    return;
  }
  InvalidateBrowserLayout(ResolveBrowser());
  if (window_host_) {
    window_host_->InvalidateLayout();
  }
  SyncFullWindowLayers();
  if (!show_global_agent_panel_ && agent_panel_anim_.GetCurrentValue() <= 0.001 &&
      global_agent_panel_) {
    global_agent_panel_->SetVisible(false);
  }
}

void SpaceOverlayView::ShowGlobalAgentPanel() {
  EnsureAgentStageAttached();
  if (!global_agent_panel_) {
    return;
  }
  global_agent_panel_->EnsureBodyAttached();
  if (!show_global_agent_panel_) {
    show_global_agent_panel_ = true;
    agent_panel_anim_.Show();
    InvalidateBrowserLayout(ResolveBrowser());
    if (window_host_) {
      window_host_->InvalidateLayout();
    }
    SyncFullWindowLayers();
  }
  if (global_agent_button_) {
    global_agent_button_->SchedulePaint();
  }
  global_agent_panel_->FocusBody();
  SyncKeyboardLock();
}

void SpaceOverlayView::HideGlobalAgentPanel() {
  if (!show_global_agent_panel_) {
    return;
  }
  show_global_agent_panel_ = false;
  agent_panel_anim_.Hide();
  InvalidateBrowserLayout(ResolveBrowser());
  if (window_host_) {
    window_host_->InvalidateLayout();
  }
  if (global_agent_button_) {
    global_agent_button_->SchedulePaint();
  }
  SyncFullWindowLayers();
  SyncKeyboardLock();
}

void SpaceOverlayView::ToggleGlobalAgentPanel() {
  if (show_global_agent_panel_) {
    HideGlobalAgentPanel();
  } else {
    ShowGlobalAgentPanel();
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
  BrowserWindowInterface* browser = ResolveBrowser();
  const gfx::Rect full = window_host_->GetLocalBounds();
  const int docked_w = GetDockedAgentPanelWidth(full.width());
  if (docked_w != last_notified_docked_w_) {
    last_notified_docked_w_ = docked_w;
    NotifyDockedAgentPanelWidthChanged(browser, docked_w);
  }
  const int top_y =
      std::clamp(GetGlobalAgentPanelTopOffset(browser), 36, 54);
  const int stage_w = std::max(0, full.right() - docked_w - full.x());
  const gfx::Rect lower_left_card(full.x(), full.y() + top_y, stage_w,
                                  std::max(0, full.height() - top_y));
  const gfx::Rect agent_stage_bounds(full.x(), full.y(), stage_w,
                                     full.height());

  const auto pre_spaces_idx =
      (spaces_card_ && spaces_card_->parent() == window_host_)
          ? window_host_->GetIndexOf(spaces_card_)
          : std::nullopt;
  const auto pre_panel_idx =
      (global_agent_panel_ && global_agent_panel_->parent() == window_host_)
          ? window_host_->GetIndexOf(global_agent_panel_)
          : std::nullopt;

  if (agent_stage_ && agent_stage_->parent() == window_host_) {
    agent_stage_->SetVisible(!show_spaces_manager_);
    window_host_->ReorderChildView(agent_stage_,
                                   window_host_->children().size());
    agent_stage_->SetBoundsRect(agent_stage_bounds);
  }
  if (spaces_card_ && spaces_card_->parent() == window_host_) {
    window_host_->ReorderChildView(spaces_card_,
                                   window_host_->children().size());
    spaces_card_->SetDockedRightWidth(docked_w);
    spaces_card_->SetBoundsRect(lower_left_card);
  }
  if (spaces_header_ && spaces_header_->parent() == window_host_) {
    window_host_->ReorderChildView(spaces_header_,
                                   window_host_->children().size());
    const gfx::Size pref = spaces_header_->GetPreferredSize();
    const int left_guard = 124;
    const int right_guard = std::max(left_guard, full.right() - 96);
    const int max_w = std::max(0, right_guard - left_guard);
    const int hdr_w = std::min(pref.width(), max_w);
    const int hdr_h = std::min(pref.height(), top_y);
    const int ideal_x = (full.width() - hdr_w) / 2;
    const int hdr_x =
        std::clamp(ideal_x, left_guard, std::max(left_guard, right_guard - hdr_w));
    const int hdr_y = std::max(0, (top_y - hdr_h) / 2);
    spaces_header_->SetBounds(hdr_x, hdr_y, hdr_w, hdr_h);
  }
  if (global_agent_panel_ &&
      global_agent_panel_->parent() == window_host_) {
    window_host_->ReorderChildView(global_agent_panel_,
                                   window_host_->children().size());
    const double anim_t = agent_panel_anim_.GetCurrentValue();
    const bool panel_visible = show_global_agent_panel_ || anim_t > 0.001;
    if (panel_visible) {
      const bool is_overlay =
          full.width() < GlobalAgentPanelView::kMinWindowWidthForDock;
      const int target_w =
          is_overlay
              ? std::clamp(
                    global_agent_panel_width_, GlobalAgentPanelView::kMinWidth,
                    std::max(GlobalAgentPanelView::kMinWidth,
                             std::min(GlobalAgentPanelView::kMaxWidth,
                                      full.width() - 48)))
              : std::clamp(
                    global_agent_panel_width_, GlobalAgentPanelView::kMinWidth,
                    std::max(GlobalAgentPanelView::kMinWidth,
                             std::min(GlobalAgentPanelView::kMaxWidth,
                                      full.width() - 520)));
      const int visible_w =
          is_overlay ? static_cast<int>(std::lround(target_w * anim_t))
                     : docked_w;
      global_agent_panel_->SetOverlayMode(is_overlay);
      global_agent_panel_->SetBounds(
          full.right() - visible_w, full.y() + top_y, target_w,
          std::max(0, full.height() - top_y));
      if (global_agent_panel_->layer()) {
        global_agent_panel_->layer()->SetOpacity(static_cast<float>(
            is_overlay ? anim_t : std::clamp(0.35 + 0.65 * anim_t, 0.0, 1.0)));
      }
      global_agent_panel_->SetVisible(true);
    } else {
      global_agent_panel_->SetVisible(false);
    }
  }
  // Global top-right [AI] [Spaces] pair sits ALWAYS at the window's top-right
  // corner above Band 1 (aligned with macOS traffic lights, centerY = 21px).
  constexpr int kBtnSize = 32;
  constexpr int kRightMargin = 8;
  constexpr int kBtnGap = 6;
  if (global_agent_button_ &&
      global_agent_button_->parent() == window_host_) {
    window_host_->ReorderChildView(global_agent_button_,
                                   window_host_->children().size());
    global_agent_button_->SetBounds(
        std::max(0, full.right() - kBtnSize * 2 - kBtnGap - kRightMargin), 5,
        kBtnSize, kBtnSize);
  }
  if (global_spaces_button_ &&
      global_spaces_button_->parent() == window_host_) {
    window_host_->ReorderChildView(global_spaces_button_,
                                   window_host_->children().size());
    global_spaces_button_->SetBounds(
        std::max(0, full.right() - kBtnSize - kRightMargin), 5, kBtnSize,
        kBtnSize);
  }
  const auto post_spaces_idx =
      (spaces_card_ && spaces_card_->parent() == window_host_)
          ? window_host_->GetIndexOf(spaces_card_)
          : std::nullopt;
  const auto post_panel_idx =
      (global_agent_panel_ && global_agent_panel_->parent() == window_host_)
          ? window_host_->GetIndexOf(global_agent_panel_)
          : std::nullopt;
  const bool z_changed =
      (pre_spaces_idx != post_spaces_idx) || (pre_panel_idx != post_panel_idx);
  if (z_changed) {
    if (views::Widget* widget = window_host_->GetWidget()) {
      widget->ReorderNativeViews();
    }
  }
}

int GetGlobalAgentPanelDockedWidth(BrowserWindowInterface* browser,
                                   int available_window_width) {
  if (!browser) {
    return 0;
  }
  SpaceOverlayView* overlay =
      SpaceService::GetInstance()->FindOverlayForBrowser(browser);
  return overlay ? overlay->GetDockedAgentPanelWidth(available_window_width)
                 : 0;
}

void ToggleGlobalAgentPanel(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }
  if (SpaceOverlayView* overlay =
          SpaceService::GetInstance()->FindOverlayForBrowser(browser)) {
    overlay->ToggleGlobalAgentPanel();
  }
}

void ShowGlobalAgentPanel(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }
  if (SpaceOverlayView* overlay =
          SpaceService::GetInstance()->FindOverlayForBrowser(browser)) {
    overlay->ShowGlobalAgentPanel();
  }
}

bool IsGlobalAgentPanelOpen(BrowserWindowInterface* browser) {
  if (!browser) {
    return false;
  }
  SpaceOverlayView* overlay =
      SpaceService::GetInstance()->FindOverlayForBrowser(browser);
  return overlay && overlay->IsGlobalAgentPanelOpen();
}

std::optional<bool> SpaceOverlayView::HeaderDragAtScreenPoint(
    const gfx::Point& screen_point) const {
  if (global_agent_panel_ && global_agent_panel_->GetVisible()) {
    gfx::Point in_panel = screen_point;
    views::View::ConvertPointFromScreen(global_agent_panel_, &in_panel);
    if (global_agent_panel_->HitTestPoint(in_panel)) {
      return false;
    }
  }
  if (global_agent_button_ && global_agent_button_->GetVisible()) {
    gfx::Point in_button = screen_point;
    views::View::ConvertPointFromScreen(global_agent_button_, &in_button);
    if (global_agent_button_->HitTestPoint(in_button)) {
      return false;
    }
  }
  if (global_spaces_button_ && global_spaces_button_->GetVisible()) {
    gfx::Point in_button = screen_point;
    views::View::ConvertPointFromScreen(global_spaces_button_, &in_button);
    if (global_spaces_button_->HitTestPoint(in_button)) {
      return false;
    }
  }
  if (spaces_header_ && spaces_header_->HitTestInteractive(screen_point)) {
    return false;
  }
  return std::nullopt;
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
                            weak_factory_.GetWeakPtr()),
        base::BindRepeating(
            [](base::WeakPtr<SpaceOverlayView> self) -> bool {
              if (!self) {
                return false;
              }
              if (self->global_agent_panel_ &&
                  self->global_agent_panel_->GetVisible() &&
                  self->global_agent_panel_->ContainsFocus()) {
                return true;
              }
              return false;
            },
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
