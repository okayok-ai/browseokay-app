// Copyright 2026 Okayok AI
// Path bytes copied out of ego lite 0.6.2.5
// (ego Framework, __TEXT file offset == vmaddr). Command opcodes match
// gfx::CommandType in this Chromium tree; the walk consumes each path exactly.

#include "chrome/browser/browseokay/ui/ego_task_icons.h"

#include <cstddef>

#include "ui/gfx/vector_icon_types.h"

namespace browseokay {
namespace {
// ego kAgentTaskBarIcon. VectorIcon 0xfc40148, path 0xd8f3cd4, 203 elements. Bar paint site 0x4491f74 passes dip size 28.
constexpr gfx::PathElement kEgoAgentTaskBarIconPath[] = {
    gfx::CANVAS_DIMENSIONS,20.0f,gfx::FILL_RULE_NONZERO,gfx::MOVE_TO,9.844f,10.23f,
    gfx::R_ARC_TO,0.4f,0.4f,0.0f,0.0f,1.0f,0.64f,-0.29f,gfx::R_LINE_TO,5.023f,3.792f,
    gfx::R_ARC_TO,0.4f,0.4f,0.0f,0.0f,1.0f,-0.176f,0.714f,gfx::R_LINE_TO,-3.195f,
    0.531f,gfx::R_ARC_TO,0.4f,0.4f,0.0f,0.0f,0.0f,-0.229f,0.125f,gfx::R_LINE_TO,
    -1.875f,2.046f,gfx::R_ARC_TO,0.4f,0.4f,0.0f,0.0f,1.0f,-0.694f,-0.301f,gfx::CLOSE,
    gfx::MOVE_TO,6.03f,12.47f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,1.06f,1.06f,
    gfx::R_LINE_TO,-1.06f,1.06f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,1.0f,1.0f,-1.06f,-1.06f,
    gfx::CLOSE,gfx::MOVE_TO,5.25f,9.0f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,0.0f,
    1.5f,gfx::R_H_LINE_TO,-1.5f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,0.0f,-1.5f,
    gfx::CLOSE,gfx::R_MOVE_TO,11.0f,0.0f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,0.0f,
    1.5f,gfx::R_H_LINE_TO,-1.5f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,0.0f,-1.5f,
    gfx::CLOSE,gfx::MOVE_TO,4.97f,5.03f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,1.06f,
    0.0f,gfx::R_LINE_TO,1.06f,1.06f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,-1.06f,
    1.061f,gfx::R_LINE_TO,-1.06f,-1.06f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,0.0f,
    -1.06f,gfx::R_MOVE_TO,8.922f,0.0f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,1.06f,
    1.06f,gfx::R_LINE_TO,-1.06f,1.061f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,1.0f,1.0f,-1.06f,
    -1.06f,gfx::CLOSE,gfx::MOVE_TO,10.0f,3.0f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,
    0.75f,0.75f,gfx::R_V_LINE_TO,1.5f,gfx::R_ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,-1.5f,
    0.0f,gfx::R_V_LINE_TO,-1.5f,gfx::ARC_TO,0.75f,0.75f,0.0f,0.0f,1.0f,10.0f,3.0f,
    gfx::CLOSE,
};
constexpr gfx::VectorIconRep kEgoAgentTaskBarIconReps[] = {{kEgoAgentTaskBarIconPath}};
constexpr gfx::VectorIcon kEgoAgentTaskBarIconIcon(kEgoAgentTaskBarIconReps,
                                       std::size(kEgoAgentTaskBarIconReps),
                                       "kAgentTaskBarIcon");
// ego kTaskStatusDoneIcon. VectorIcon 0xfc40800, path 0xd8fc650, 85 elements. Status==3 paint site 0x87b2fa4 passes dip size 20. No PATH_COLOR and no FILL_RULE_NONZERO, so the check is an even-odd hole in the disc.
constexpr gfx::PathElement kEgoTaskStatusDoneIconPath[] = {
    gfx::CANVAS_DIMENSIONS,24.0f,gfx::MOVE_TO,12.0f,4.8f,gfx::CUBIC_TO,15.9765f,4.8f,
    19.2f,8.02355f,19.2f,12.0f,gfx::CUBIC_TO,19.2f,15.9765f,15.9765f,19.2f,12.0f,19.2f,
    gfx::CUBIC_TO,8.02355f,19.2f,4.8f,15.9765f,4.8f,12.0f,gfx::CUBIC_TO,4.8f,8.02355f,
    8.02355f,4.8f,12.0f,4.8f,gfx::CLOSE,gfx::MOVE_TO,14.6578f,8.91914f,gfx::CUBIC_TO,
    14.2816f,8.70957f,13.807f,8.84423f,13.5973f,9.22031f,gfx::LINE_TO,11.4047f,
    13.1543f,gfx::LINE_TO,10.0078f,11.8629f,gfx::CUBIC_TO,9.69134f,11.5706f,9.19734f,
    11.591f,8.90508f,11.9074f,gfx::CUBIC_TO,8.6131f,12.2237f,8.63246f,12.7167f,
    8.94844f,13.009f,gfx::LINE_TO,10.5152f,14.4563f,gfx::CUBIC_TO,11.1717f,15.062f,
    12.2227f,14.8933f,12.6574f,14.1129f,gfx::LINE_TO,14.959f,9.97969f,gfx::CUBIC_TO,
    15.1686f,9.60346f,15.0339f,9.12886f,14.6578f,8.91914f,gfx::CLOSE,
};
constexpr gfx::VectorIconRep kEgoTaskStatusDoneIconReps[] = {{kEgoTaskStatusDoneIconPath}};
constexpr gfx::VectorIcon kEgoTaskStatusDoneIconIcon(kEgoTaskStatusDoneIconReps,
                                       std::size(kEgoTaskStatusDoneIconReps),
                                       "kTaskStatusDoneIcon");
// ego failed mark is kErrorIcon (no kTaskStatusFailedIcon string). VectorIcon 0xfde6dd0, path 0xdc0db94, 331 elements. Status==4 at 0x87b2f40 loads this icon and the same paint passes dip size 20.
constexpr gfx::PathElement kEgoTaskStatusFailedIconPath[] = {
    gfx::CANVAS_DIMENSIONS,24.0f,gfx::FILL_RULE_NONZERO,gfx::MOVE_TO,12.71f,16.71f,
    gfx::ARC_TO,0.96f,0.96f,0.0f,0.0f,0.0f,13.0f,16.0f,gfx::R_ARC_TO,0.96f,0.96f,0.0f,
    0.0f,0.0f,-0.29f,-0.71f,gfx::ARC_TO,0.96f,0.96f,0.0f,0.0f,0.0f,12.0f,15.0f,
    gfx::R_ARC_TO,0.96f,0.96f,0.0f,0.0f,0.0f,-0.71f,0.29f,gfx::R_ARC_TO,0.96f,0.96f,
    0.0f,0.0f,0.0f,-0.29f,0.71f,gfx::R_CUBIC_TO,0.0f,0.28f,0.1f,0.52f,0.29f,0.71f,
    gfx::R_CUBIC_TO,0.19f,0.19f,0.43f,0.29f,0.71f,0.29f,gfx::R_CUBIC_TO,0.28f,0.0f,
    0.52f,-0.1f,0.71f,-0.29f,gfx::CLOSE,gfx::R_MOVE_TO,0.0f,-4.0f,gfx::ARC_TO,0.96f,
    0.96f,0.0f,0.0f,0.0f,13.0f,12.0f,gfx::V_LINE_TO,8.0f,gfx::R_ARC_TO,0.96f,0.96f,
    0.0f,0.0f,0.0f,-0.29f,-0.71f,gfx::ARC_TO,0.96f,0.96f,0.0f,0.0f,0.0f,12.0f,7.0f,
    gfx::R_ARC_TO,0.96f,0.96f,0.0f,0.0f,0.0f,-0.71f,0.29f,gfx::ARC_TO,0.96f,0.96f,0.0f,
    0.0f,0.0f,11.0f,8.0f,gfx::R_V_LINE_TO,4.0f,gfx::R_CUBIC_TO,0.0f,0.28f,0.1f,0.52f,
    0.29f,0.71f,gfx::R_CUBIC_TO,0.19f,0.19f,0.43f,0.29f,0.71f,0.29f,gfx::R_CUBIC_TO,
    0.28f,0.0f,0.52f,-0.1f,0.71f,-0.29f,gfx::CLOSE,gfx::MOVE_TO,12.0f,22.0f,
    gfx::R_ARC_TO,9.69f,9.69f,0.0f,0.0f,1.0f,-3.9f,-0.79f,gfx::R_ARC_TO,9.99f,9.99f,
    0.0f,0.0f,1.0f,-3.18f,-2.14f,gfx::R_ARC_TO,9.99f,9.99f,0.0f,0.0f,1.0f,-2.14f,
    -3.18f,gfx::ARC_TO,9.69f,9.69f,0.0f,0.0f,1.0f,2.0f,12.0f,gfx::R_CUBIC_TO,0.0f,
    -1.38f,0.26f,-2.68f,0.79f,-3.9f,gfx::R_ARC_TO,9.99f,9.99f,0.0f,0.0f,1.0f,2.14f,
    -3.18f,gfx::R_ARC_TO,9.99f,9.99f,0.0f,0.0f,1.0f,3.18f,-2.14f,gfx::ARC_TO,9.69f,
    9.69f,0.0f,0.0f,1.0f,12.0f,2.0f,gfx::R_CUBIC_TO,1.38f,0.0f,2.68f,0.26f,3.9f,0.79f,
    gfx::R_ARC_TO,9.99f,9.99f,0.0f,0.0f,1.0f,3.18f,2.14f,gfx::R_ARC_TO,9.99f,9.99f,
    0.0f,0.0f,1.0f,2.14f,3.18f,gfx::ARC_TO,9.69f,9.69f,0.0f,0.0f,1.0f,22.0f,12.0f,
    gfx::R_ARC_TO,9.69f,9.69f,0.0f,0.0f,1.0f,-0.79f,3.9f,gfx::R_ARC_TO,9.99f,9.99f,
    0.0f,0.0f,1.0f,-2.14f,3.18f,gfx::R_ARC_TO,9.99f,9.99f,0.0f,0.0f,1.0f,-3.18f,2.14f,
    gfx::ARC_TO,9.69f,9.69f,0.0f,0.0f,1.0f,12.0f,22.0f,gfx::CLOSE,gfx::R_MOVE_TO,0.0f,
    -2.0f,gfx::R_CUBIC_TO,2.23f,0.0f,4.13f,-0.77f,5.68f,-2.32f,gfx::CUBIC_TO,19.23f,
    16.13f,20.0f,14.23f,20.0f,12.0f,gfx::R_CUBIC_TO,0.0f,-2.23f,-0.77f,-4.12f,-2.32f,
    -5.68f,gfx::CUBIC_TO,16.13f,4.77f,14.23f,4.0f,12.0f,4.0f,gfx::R_CUBIC_TO,-2.23f,
    0.0f,-4.12f,0.77f,-5.68f,2.32f,gfx::CUBIC_TO,4.77f,7.88f,4.0f,9.77f,4.0f,12.0f,
    gfx::R_CUBIC_TO,0.0f,2.23f,0.77f,4.13f,2.32f,5.68f,gfx::CUBIC_TO,7.88f,19.23f,
    9.77f,20.0f,12.0f,20.0f,gfx::CLOSE,gfx::R_MOVE_TO,0.0f,-8.0f,gfx::CLOSE,
};
constexpr gfx::VectorIconRep kEgoTaskStatusFailedIconReps[] = {{kEgoTaskStatusFailedIconPath}};
constexpr gfx::VectorIcon kEgoTaskStatusFailedIconIcon(kEgoTaskStatusFailedIconReps,
                                       std::size(kEgoTaskStatusFailedIconReps),
                                       "kErrorIcon");
}  // namespace

const gfx::VectorIcon& EgoAgentTaskBarIcon() {
  return kEgoAgentTaskBarIconIcon;
}

const gfx::VectorIcon& EgoTaskStatusDoneIcon() {
  return kEgoTaskStatusDoneIconIcon;
}

const gfx::VectorIcon& EgoTaskStatusFailedIcon() {
  return kEgoTaskStatusFailedIconIcon;
}

}  // namespace browseokay
