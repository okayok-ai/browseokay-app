// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/task_status_ring_view.h"

#include <cmath>

#include "cc/paint/paint_flags.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkRect.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/skia_conversions.h"

namespace browseokay {
namespace {

// Recovered from ego TaskStatusRingView's constructor argument (float at
// the call site) and OnPaint (inset by half the stroke, sweep 180).
constexpr float kStrokeDip = 2.8f;
constexpr int kRingDip = 16;
// StartAutomaticAnimation keeps a clock; the painted angle uses this period.
constexpr double kRevolutionUs = 2000000.0;

SkColor RingColor(const views::View& view) {
  if (const ui::ColorProvider* provider = view.GetColorProvider()) {
    return provider->GetColor(ui::kColorThrobber);
  }
  return SkColorSetRGB(0x8A, 0xB4, 0xF8);
}

cc::PaintFlags StrokePaint(SkColor color) {
  cc::PaintFlags paint;
  paint.setStyle(cc::PaintFlags::kStroke_Style);
  paint.setStrokeWidth(kStrokeDip);
  paint.setAntiAlias(true);
  paint.setStrokeCap(cc::PaintFlags::kRound_Cap);
  paint.setColor(color);
  return paint;
}

}  // namespace

TaskStatusRingView::TaskStatusRingView() {
  SetPreferredSize(gfx::Size(kRingDip, kRingDip));
  SetCanProcessEventsWithinSubtree(false);
}

TaskStatusRingView::~TaskStatusRingView() {
  timer_.Stop();
}

void TaskStatusRingView::SetPhase(TaskRingPhase phase) {
  if (phase == phase_) {
    return;
  }
  phase_ = phase;
  if (phase == TaskRingPhase::kSpin) {
    if (spin_start_.is_null()) {
      spin_start_ = base::TimeTicks::Now();
    }
    timer_.Start(FROM_HERE, base::Milliseconds(32), this,
                 &TaskStatusRingView::OnTick);
  } else {
    timer_.Stop();
  }
  SchedulePaint();
}

void TaskStatusRingView::OnTick() {
  SchedulePaint();
}

void TaskStatusRingView::OnPaint(gfx::Canvas* canvas) {
  gfx::Rect oval = GetLocalBounds();
  const int inset = static_cast<int>(std::ceil(kStrokeDip / 2.0f));
  oval.Inset(inset);
  if (oval.IsEmpty()) {
    return;
  }
  const SkRect sk_oval = gfx::RectToSkRect(oval);
  const SkColor color = RingColor(*this);

  if (phase_ == TaskRingPhase::kDone || phase_ == TaskRingPhase::kFailed) {
    // Task-list completion mark replaces the arc. Failed uses the same
    // stroke weight with a cross so the state is not the done check.
    const SkColor mark =
        phase_ == TaskRingPhase::kFailed ? SkColorSetRGB(0xF2, 0x8B, 0x82)
                                         : SK_ColorWHITE;
    canvas->sk_canvas()->drawOval(sk_oval, StrokePaint(SkColorSetA(mark, 0x55)));
    cc::PaintFlags stroke = StrokePaint(mark);
    const float l = oval.x() + oval.width() * 0.28f;
    const float r = oval.right() - oval.width() * 0.28f;
    const float t = oval.y() + oval.height() * 0.28f;
    const float b = oval.bottom() - oval.height() * 0.28f;
    const float mid_x = oval.x() + oval.width() * 0.42f;
    const float mid_y = oval.bottom() - oval.height() * 0.32f;
    cc::PaintCanvas* sk = canvas->sk_canvas();
    if (phase_ == TaskRingPhase::kDone) {
      sk->drawLine(l, oval.y() + oval.height() * 0.52f, mid_x, mid_y, stroke);
      sk->drawLine(mid_x, mid_y, r, t, stroke);
    } else {
      sk->drawLine(l, t, r, b, stroke);
      sk->drawLine(r, t, l, b, stroke);
    }
    return;
  }

  // Dim track. Ego's pill photos read as the sparkle plus a short arc,
  // not a second solid circle, so the track stays well under the arc.
  canvas->sk_canvas()->drawOval(sk_oval,
                                StrokePaint(SkColorSetA(color, 0x28)));

  float start_angle = 0.f;
  if (phase_ == TaskRingPhase::kSpin && !spin_start_.is_null()) {
    const double elapsed_us =
        (base::TimeTicks::Now() - spin_start_).InMicrosecondsF();
    start_angle =
        static_cast<float>(std::fmod(elapsed_us / kRevolutionUs, 1.0) * 360.0);
  }
  // PaintCanvas::drawArc has no useCenter flag. Sweep is 180 degrees.
  canvas->sk_canvas()->drawArc(sk_oval, start_angle, 180.f, StrokePaint(color));
}

BEGIN_METADATA(TaskStatusRingView)
END_METADATA

}  // namespace browseokay
