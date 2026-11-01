// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/task_status_ring_view.h"

#include <cmath>

#include "cc/paint/paint_flags.h"
#include "chrome/browser/browseokay/ui/ego_task_icons.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkRect.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/paint_vector_icon.h"

namespace browseokay {
namespace {

// Recovered from ego TaskStatusRingView's constructor argument (float at
// the call site) and OnPaint (inset by half the stroke, sweep 180).
constexpr float kStrokeDip = 2.8f;
constexpr int kRingDip = 16;
// Status painter passes 20 dip for both kTaskStatusDoneIcon and kErrorIcon.
constexpr int kMarkDip = 20;
// Color ids 1695 (done) and 1858 (failed) sit past ego's kColor name table.
// The glyphs are monochrome, so they use the same greens and reds as the
// status words. The done check is a hole, not a second paint color.
constexpr SkColor kDoneMark = SkColorSetRGB(0x81, 0xC9, 0x95);
constexpr SkColor kFailedMark = SkColorSetRGB(0xF2, 0x8B, 0x82);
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
  const int dip = (phase == TaskRingPhase::kDone || phase == TaskRingPhase::kFailed)
                      ? kMarkDip
                      : kRingDip;
  SetPreferredSize(gfx::Size(dip, dip));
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
  if (phase_ == TaskRingPhase::kDone || phase_ == TaskRingPhase::kFailed) {
    const bool failed = phase_ == TaskRingPhase::kFailed;
    gfx::PaintVectorIcon(canvas,
                         failed ? EgoTaskStatusFailedIcon()
                                : EgoTaskStatusDoneIcon(),
                         kMarkDip, failed ? kFailedMark : kDoneMark);
    return;
  }

  gfx::Rect oval = GetLocalBounds();
  const int inset = static_cast<int>(std::ceil(kStrokeDip / 2.0f));
  oval.Inset(inset);
  if (oval.IsEmpty()) {
    return;
  }
  const SkRect sk_oval = gfx::RectToSkRect(oval);
  const SkColor color = RingColor(*this);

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
