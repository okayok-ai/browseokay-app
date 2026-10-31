// Copyright 2026 Okayok AI
// Phase 1: ego.* command dispatch. Agent-facing shapes match native-bindings-api.
// SpaceService / CDP router land in later H2 steps — unimplemented methods return
// faithful {error, error_code} objects (not redesigned APIs).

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
  base::Value Dispatch(const std::string& name, const base::Value::List& params);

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
