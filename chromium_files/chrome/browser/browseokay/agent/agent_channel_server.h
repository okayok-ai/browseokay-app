// Copyright 2026 Okayok AI. Phase 1 scaffold.
// Faithful Browseokay AgentChannel listener (Unix domain socket).
// Agent-facing contract matches ego lite native bindings; transport is UDS JSON
// (documented deviation vs ego mach/Mojo). No Phase-2 redesigns.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CHANNEL_SERVER_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CHANNEL_SERVER_H_

#include <memory>
#include <string>

#include "base/files/file_path.h"
#include "base/memory/weak_ptr.h"

namespace browseokay {

// Listens on agent.sock (0700 dir). Full accept/JSON loop lands with .cc body +
// chrome/browser/BUILD.gn wiring (separate patch; branding patches untouched).
class AgentChannelServer {
 public:
  AgentChannelServer();
  ~AgentChannelServer();

  AgentChannelServer(const AgentChannelServer&) = delete;
  AgentChannelServer& operator=(const AgentChannelServer&) = delete;

  // Start listening. |socket_path| empty → platform default under user data.
  bool Start(const base::FilePath& socket_path);
  void Stop();

  bool is_running() const { return running_; }

 private:
  bool running_ = false;
  base::FilePath socket_path_;
  base::WeakPtrFactory<AgentChannelServer> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CHANNEL_SERVER_H_
