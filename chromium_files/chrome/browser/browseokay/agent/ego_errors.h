// Copyright 2026 Okayok AI
// Phase 1: stable ego error_code strings — match browseokay-agent native-bindings-api.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_ERRORS_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_ERRORS_H_

namespace browseokay::ego_errors {

inline constexpr char kBrowserUnavailable[] = "EGO_BROWSER_UNAVAILABLE";
inline constexpr char kCdpChannelUnavailable[] = "EGO_CDP_CHANNEL_UNAVAILABLE";
inline constexpr char kCdpSendFailed[] = "EGO_CDP_SEND_FAILED";
inline constexpr char kInvalidArgument[] = "EGO_INVALID_ARGUMENT";
inline constexpr char kInvalidResultPayload[] = "EGO_INVALID_RESULT_PAYLOAD";
inline constexpr char kOperationFailed[] = "EGO_OPERATION_FAILED";
inline constexpr char kProfileNotFound[] = "EGO_PROFILE_NOT_FOUND";
inline constexpr char kResultConversionFailed[] = "EGO_RESULT_CONVERSION_FAILED";
inline constexpr char kSnapshotFailed[] = "EGO_SNAPSHOT_FAILED";
inline constexpr char kTaskHostDisconnected[] = "EGO_TASK_HOST_DISCONNECTED";
inline constexpr char kTaskSpaceInactive[] = "EGO_TASK_SPACE_INACTIVE";
inline constexpr char kTaskSpaceNameInUse[] = "EGO_TASK_SPACE_NAME_IN_USE";
inline constexpr char kTaskSpaceNotFound[] = "EGO_TASK_SPACE_NOT_FOUND";
inline constexpr char kTaskSpaceNotSelected[] = "EGO_TASK_SPACE_NOT_SELECTED";
inline constexpr char kTaskSpaceUnavailable[] = "EGO_TASK_SPACE_UNAVAILABLE";
inline constexpr char kTaskSpaceUserInControl[] = "EGO_TASK_SPACE_USER_IN_CONTROL";
inline constexpr char kWebContentsUnavailable[] = "EGO_WEB_CONTENTS_UNAVAILABLE";

}  // namespace browseokay::ego_errors

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_ERRORS_H_
