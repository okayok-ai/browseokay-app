// Copyright 2026 Okayok AI
// Process-lifetime holder for AgentChannelServer (started from browser main).

#ifndef CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_

#include <memory>

#include "base/no_destructor.h"
#include "chrome/browser/browseokay/agent/agent_channel_server.h"

namespace browseokay {

class BrowseokayAgentService {
 public:
  static BrowseokayAgentService* GetInstance();

  BrowseokayAgentService(const BrowseokayAgentService&) = delete;
  BrowseokayAgentService& operator=(const BrowseokayAgentService&) = delete;

  // Starts the AgentChannel accept loop. Safe to call multiple times.
  void Start();
  void Stop();

  AgentChannelServer* server() { return server_.get(); }

 private:
  friend class base::NoDestructor<BrowseokayAgentService>;
  BrowseokayAgentService();
  ~BrowseokayAgentService();

  std::unique_ptr<AgentChannelServer> server_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_
