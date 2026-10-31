// Copyright 2026 Okayok AI. Phase 1 scaffold.
// Stub implementation — Start/Stop only. Accept loop + EgoCommandDispatcher
// require wiring into BrowserProcess (chrome_browser_main patch) before use.

#include "chrome/browser/browseokay/agent/agent_channel_server.h"

namespace browseokay {

AgentChannelServer::AgentChannelServer() = default;
AgentChannelServer::~AgentChannelServer() {
  Stop();
}

bool AgentChannelServer::Start(const base::FilePath& socket_path) {
  if (running_) {
    return true;
  }
  socket_path_ = socket_path;
  // TODO(phase1): net::UnixDomainServerSocket listen + uid check (design §5.2).
  // Intentionally incomplete until BUILD.gn dependency is landed — do not fake
  // success that would diverge from ego readiness semantics.
  running_ = false;
  return false;
}

void AgentChannelServer::Stop() {
  running_ = false;
}

}  // namespace browseokay
