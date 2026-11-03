// Copyright 2026 Okayok AI
// Phase 1: mini Target/Browser domain + sessionId routing (design §5.3).

#ifndef CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_CDP_ROUTER_H_
#define CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_CDP_ROUTER_H_

#include <optional>
#include <string>

#include "base/values.h"

namespace browseokay {

class Space;
class SpaceDevToolsClient;

// Handles one inbound CDP JSON string for |space|.
// On success may push responses via |client| sinks; on hard failure returns
// an error message + ego error_code for the connection to emit as cdpErr.
struct SpaceCdpResult {
  bool ok = false;
  std::string error_message;
  std::string error_code;
};

// |cdp_json| is the raw CDP protocol message (already a JSON object string).
// |space| must be agent-owned and not user_in_control (caller may pre-check).
SpaceCdpResult HandleSpaceCdpMessage(Space& space, const std::string& cdp_json);

// Build a CDP success/error response object as JSON string for a request id.
std::string MakeCdpSuccess(int id,
                           base::DictValue result,
                           const std::optional<std::string>& session_id);
std::string MakeCdpError(int id,
                         int code,
                         const std::string& message,
                         const std::optional<std::string>& session_id);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_CDP_ROUTER_H_
