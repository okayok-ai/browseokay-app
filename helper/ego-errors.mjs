/**
 * Phase 1: stable ego error codes — mirror browseokay-agent ego-errors.ts / native-bindings-api.md.
 * No Browseokay-only codes.
 */

export const EGO_ERROR_CODES = Object.freeze([
  "EGO_BROWSER_UNAVAILABLE",
  "EGO_CDP_CHANNEL_UNAVAILABLE",
  "EGO_CDP_SEND_FAILED",
  "EGO_INVALID_ARGUMENT",
  "EGO_INVALID_RESULT_PAYLOAD",
  "EGO_OPERATION_FAILED",
  "EGO_PROFILE_NOT_FOUND",
  "EGO_RESULT_CONVERSION_FAILED",
  "EGO_SNAPSHOT_FAILED",
  "EGO_TASK_HOST_DISCONNECTED",
  "EGO_TASK_SPACE_INACTIVE",
  "EGO_TASK_SPACE_NAME_IN_USE",
  "EGO_TASK_SPACE_NOT_FOUND",
  "EGO_TASK_SPACE_NOT_SELECTED",
  "EGO_TASK_SPACE_UNAVAILABLE",
  "EGO_TASK_SPACE_USER_IN_CONTROL",
  "EGO_WEB_CONTENTS_UNAVAILABLE",
]);

/** Throw TypeError with ego error_code (argument validation). */
export function invalidArgument(message) {
  const err = new TypeError(message);
  err.error_code = "EGO_INVALID_ARGUMENT";
  return err;
}

/** Reject-style Error used by snapshot() failures. */
export function egoRejectError(message, errorCode) {
  const err = new Error(message);
  err.error_code = errorCode;
  return err;
}
