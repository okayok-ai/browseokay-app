// Copyright 2026 Okayok AI
// Phase 1: ego.* command dispatch. Agent-facing shapes match native-bindings-api.
// SpaceService is wired for M1 task-space methods. CDP router / snapshot /
// mouse-highlight remain stubs with faithful {error, error_code} shapes.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_COMMAND_DISPATCHER_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_COMMAND_DISPATCHER_H_

#include <optional>
#include <string>

#include "base/values.h"

namespace browseokay {

class EgoCommandDispatcher {
 public:
  EgoCommandDispatcher();
  ~EgoCommandDispatcher();

  EgoCommandDispatcher(const EgoCommandDispatcher&) = delete;
  EgoCommandDispatcher& operator=(const EgoCommandDispatcher&) = delete;

  // Selects the connection's current task space (ego.useTaskSpace is local in
  // the Helper; browser also honors optional per-request "space" field).
  void SetSelectedSpaceId(std::optional<int> space_id);
  std::optional<int> selected_space_id() const { return selected_space_id_; }

  // Returns the JSON result payload for method |name| with |params|.
  // Never throws; failures use {error, error_code} or snapshot-style errors
  // encoded as {"__reject__":true,"message":"...","error_code":"..."}.
  base::Value Dispatch(const std::string& name, const base::ListValue& params);

 private:
  base::Value ErrorResult(const std::string& message,
                          const std::string& error_code) const;
  base::Value RejectResult(const std::string& message,
                           const std::string& error_code) const;
  base::Value NotImplemented(const std::string& name) const;

  base::Value GetBrowserVersion();
  base::Value ListProfiles();

  std::optional<int> selected_space_id_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_COMMAND_DISPATCHER_H_
