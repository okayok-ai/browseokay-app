// Copyright 2026 Okayok AI
// ego TaskStatusRingView: stroke 2.8 dip, 180 degree arc, one turn per 2s.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_TASK_STATUS_RING_VIEW_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_TASK_STATUS_RING_VIEW_H_

#include "base/time/time.h"
#include "base/timer/timer.h"
#include "ui/views/view.h"

namespace browseokay {

// Window ring phases. kSpin / kHold use ego's 180 degree arc.
// kDone paints kTaskStatusDoneIcon. kFailed paints kErrorIcon, which is
// the glyph the status==4 branch loads. Neither is a stroked check or cross.
enum class TaskRingPhase {
  kSpin,
  kHold,
  kDone,
  kFailed,
};

// Painted copy of ego lite task_status_ring_view.cc OnPaint /
// StartAutomaticAnimation. The arc start angle is elapsed microseconds
// divided by 2e6, times 360. Sweep stays 180 degrees.
class TaskStatusRingView : public views::View {
  METADATA_HEADER(TaskStatusRingView, views::View)

 public:
  TaskStatusRingView();
  ~TaskStatusRingView() override;

  TaskStatusRingView(const TaskStatusRingView&) = delete;
  TaskStatusRingView& operator=(const TaskStatusRingView&) = delete;

  // kSpin keeps repainting. kHold freezes the arc. kDone / kFailed
  // replace the arc with the extracted vector icon at 20 dip.
  void SetPhase(TaskRingPhase phase);
  void RefreshPref();

 protected:
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  void OnTick();

  TaskRingPhase phase_ = TaskRingPhase::kHold;
  base::TimeTicks spin_start_;
  base::RepeatingTimer timer_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_TASK_STATUS_RING_VIEW_H_
