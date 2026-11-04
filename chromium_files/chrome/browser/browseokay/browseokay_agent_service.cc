// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/browseokay_agent_service.h"

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"
#include "base/threading/thread.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/agent/agent_channel_server.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"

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

// static
void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  // design §5.2: 默认关. An agent cannot attach until the user turns this on.
  registry->RegisterBooleanPref(kAgentChannelEnabledPref, false);
}

base::CallbackListSubscription
BrowseokayAgentService::AddConnectionCountCallback(
    base::RepeatingCallback<void(int)> callback) {
  return connection_count_callbacks_.Add(std::move(callback));
}

void BrowseokayAgentService::DisconnectAllAgents() {
  if (!io_thread_) {
    return;
  }
  io_thread_->task_runner()->PostTask(
      FROM_HERE,
      base::BindOnce(&BrowseokayAgentService::DisconnectAllOnIOThread,
                     base::Unretained(this)));
}

void BrowseokayAgentService::DisconnectAllOnIOThread() {
  if (server_) {
    server_->DisconnectAll();
  }
}

void BrowseokayAgentService::NoteConnectionCount(int count) {
  if (connection_count_ == count) {
    return;
  }
  connection_count_ = count;
  connection_count_callbacks_.Notify(count);
}

scoped_refptr<base::SingleThreadTaskRunner>
BrowseokayAgentService::io_task_runner() const {
  return io_thread_ ? io_thread_->task_runner() : nullptr;
}

void BrowseokayAgentService::Start() {
#if BUILDFLAG(IS_POSIX)
  PrefService* local_state = g_browser_process->local_state();
  if (!pref_registrar_.prefs()) {
    pref_registrar_.Init(local_state);
    pref_registrar_.Add(
        kAgentChannelEnabledPref,
        base::BindRepeating(&BrowseokayAgentService::OnPrefChanged,
                            base::Unretained(this)));
  }
  if (!io_thread_) {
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
  }
  OnPrefChanged();
#else
  VLOG(1) << "browseokay: AgentChannel not started on this platform yet";
#endif
}

void BrowseokayAgentService::OnPrefChanged() {
  if (!io_thread_) {
    return;
  }
  const bool enabled =
      g_browser_process->local_state()->GetBoolean(kAgentChannelEnabledPref);
  io_thread_->task_runner()->PostTask(
      FROM_HERE, base::BindOnce(&BrowseokayAgentService::ApplyOnIOThread,
                                base::Unretained(this), enabled));
}

void BrowseokayAgentService::ApplyOnIOThread(bool enabled) {
  DCHECK(io_thread_ && io_thread_->task_runner()->BelongsToCurrentThread());
  if (!server_) {
    server_ = std::make_unique<AgentChannelServer>(base::BindRepeating(
        [](int count) {
          content::GetUIThreadTaskRunner({})->PostTask(
              FROM_HERE,
              base::BindOnce(&BrowseokayAgentService::NoteConnectionCount,
                             base::Unretained(GetInstance()), count));
        }));
  }
  if (enabled) {
    if (!server_->Start(base::FilePath())) {
      LOG(ERROR) << "browseokay: AgentChannelServer failed to start";
    }
    return;
  }
  // Off: drop listeners and remove the socket so a new agent cannot attach.
  server_->Stop();
  base::DeleteFile(AgentChannelServer::DefaultSocketPath());
}

void BrowseokayAgentService::Stop() {
  pref_registrar_.RemoveAll();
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
