// Copyright 2026 Okayok AI
// Wording taken from ego lite 0.6.2.5. Callers branch on error_code; the
// text is what the native bridge returns before ego-browser rewrites it.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_MESSAGES_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_MESSAGES_H_

#include <string>

#include "base/strings/string_number_conversions.h"

namespace browseokay {

// listTaskSpaces / CDP when the numeric id is not in the registry.
inline std::string EgoTaskSpaceNotFoundMessage(int id) {
  return "Task space " + base::NumberToString(id) +
         " does not exist. Create a new task space, or list the task spaces "
         "to reuse an existing one.";
}

// Commands against a Space the agent does not currently own (user window,
// or a task that finish/stop already returned).
inline std::string EgoTaskSpaceInactiveMessage(int id) {
  return "Task space " + base::NumberToString(id) +
         " is not assigned to an agent. Claim this task space before sending "
         "commands.";
}

// Raw CDP, before the message reaches the page. No numeric id.
inline constexpr char kEgoCdpNotSelected[] = "Task space not selected.";
inline constexpr char kEgoCdpNotFound[] =
    "Task space does not exist. Create a new task space, or list the task "
    "spaces to reuse an existing one.";
inline constexpr char kEgoCdpInactive[] =
    "Task space is not assigned to an agent. Claim this task space before "
    "sending CDP messages.";
inline constexpr char kEgoCdpUserInControl[] = "The task is under user control.";

inline std::string EgoTaskSpaceNameInUseMessage(const std::string& name) {
  return "A task space named \"" + name +
         "\" already exists. Do not create another task space for the same "
         "user task; reuse the existing one.";
}

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_MESSAGES_H_
