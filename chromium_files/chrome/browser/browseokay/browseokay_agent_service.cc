// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/browseokay_agent_service.h"

#include "base/no_destructor.h"
#include "build/build_config.h"
#include "base/logging.h"

namespace browseokay {

// static
BrowseokayAgentService* BrowseokayAgentService::GetInstance() {
  static base::NoDestructor<BrowseokayAgentService> instance;
  return instance.get();
}

BrowseokayAgentService::BrowseokayAgentService() = default;
BrowseokayAgentService::~BrowseokayAgentService() {
  Stop();
}

void BrowseokayAgentService::Start() {
#if BUILDFLAG(IS_POSIX)
  if (!server_) {
    server_ = std::make_unique<AgentChannelServer>();
  }
  if (!server_->Start(base::FilePath())) {
    LOG(ERROR) << "browseokay: AgentChannelServer failed to start";
  }
#else
  // Windows AgentChannel (named pipe) is owned by the parallel Windows track.
  VLOG(1) << "browseokay: AgentChannel not started on this platform yet";
#endif
}

void BrowseokayAgentService::Stop() {
  if (server_) {
    server_->Stop();
  }
}

}  // namespace browseokay
