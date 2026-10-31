// Copyright 2026 Okayok AI
// Phase 1: ego.* command dispatch. Agent-facing shapes match native-bindings-api.
// SpaceService handles M1 task-space + M2 snapshot + M3 mouse highlight.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_COMMAND_DISPATCHER_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_EGO_COMMAND_DISPATCHER_H_

#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/values.h"

namespace browseokay {

class EgoCommandDispatcher {
 public:
  using DispatchCallback = base::OnceCallback<void(base::Value)>;

  EgoCommandDispatcher();
  ~EgoCommandDispatcher();

  EgoCommandDispatcher(const EgoCommandDispatcher&) = delete;
  EgoCommandDispatcher& operator=(const EgoCommandDispatcher&) = delete;

  // Selects the connection's current task space (ego.useTaskSpace is local in
  // the Helper; browser also honors optional per-request "space" field).
  void SetSelectedSpaceId(std::optional<int> space_id);
  std::optional<int> selected_space_id() const { return selected_space_id_; }

  // Sync dispatch for methods that complete immediately.
  base::Value Dispatch(const std::string& name, const base::ListValue& params);

  // Async path for snapshot (GetAIPageContent). Always invokes |callback|
  // exactly once with the JSON result payload (or __reject__ / error dict).
  void DispatchAsync(const std::string& name,
                     const base::ListValue& params,
                     DispatchCallback callback);

  // True when |name| must use DispatchAsync.
  static bool IsAsyncMethod(const std::string& name);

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
