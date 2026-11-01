// Copyright 2026 Okayok AI
// Icons lifted from ego lite's task bar and task-status painter.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_EGO_TASK_ICONS_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_EGO_TASK_ICONS_H_

namespace gfx {
struct VectorIcon;
}

namespace browseokay {

// kAgentTaskBarIcon. The bar paints it at 28 dip.
const gfx::VectorIcon& EgoAgentTaskBarIcon();

// kTaskStatusDoneIcon. The status painter paints it at 20 dip.
// Even-odd fill: the check is a hole in the disc.
const gfx::VectorIcon& EgoTaskStatusDoneIcon();

// Status failed loads kErrorIcon, painted at 20 dip. There is no
// kTaskStatusFailedIcon in the ego binary.
const gfx::VectorIcon& EgoTaskStatusFailedIcon();

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_EGO_TASK_ICONS_H_
