// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/browseokay_agent_service.h"

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"
#include "base/threading/thread.h"
#include "build/build_config.h"
#include "chrome/browser/browseokay/agent/agent_channel_server.h"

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

scoped_refptr<base::SingleThreadTaskRunner>
BrowseokayAgentService::io_task_runner() const {
  return io_thread_ ? io_thread_->task_runner() : nullptr;
}

void BrowseokayAgentService::Start() {
#if BUILDFLAG(IS_POSIX)
  if (io_thread_) {
    return;
  }
  // net::UnixDomainServerSocket / StreamSocket require a MessagePumpForIO.
  // PostBrowserStart runs on the UI thread, so we host sockets here.
  io_thread_ = std::make_unique<base::Thread>("BrowseokayAgentIO");
  base::Thread::Options options;
  options.message_pump_type = base::MessagePumpType::IO;
  if (!io_thread_->StartWithOptions(std::move(options))) {
    LOG(ERROR) << "browseokay: failed to start AgentChannel IO thread";
    io_thread_.reset();
    return;
  }
  io_thread_->task_runner()->PostTask(
      FROM_HERE, base::BindOnce(&BrowseokayAgentService::StartOnIOThread,
                                base::Unretained(this)));
#else
  VLOG(1) << "browseokay: AgentChannel not started on this platform yet";
#endif
}

void BrowseokayAgentService::StartOnIOThread() {
  DCHECK(io_thread_ && io_thread_->task_runner()->BelongsToCurrentThread());
  if (!server_) {
    server_ = std::make_unique<AgentChannelServer>();
  }
  if (!server_->Start(base::FilePath())) {
    LOG(ERROR) << "browseokay: AgentChannelServer failed to start";
  }
}

void BrowseokayAgentService::Stop() {
  if (!io_thread_) {
    return;
  }
  io_thread_->task_runner()->PostTask(
      FROM_HERE, base::BindOnce(&BrowseokayAgentService::StopOnIOThread,
                                base::Unretained(this)));
  io_thread_->Stop();
  io_thread_.reset();
}

void BrowseokayAgentService::StopOnIOThread() {
  if (server_) {
    server_->Stop();
    server_.reset();
  }
}

}  // namespace browseokay
