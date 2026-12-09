// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/browseokay_agent_service.h"

#include "chrome/browser/browseokay/shell/local_shell.h"

#include "chrome/common/chrome_switches.h"

#include "base/command_line.h"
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
#include "chrome/browser/browseokay/harness/browseokay_harness_manager.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"

namespace browseokay {
namespace {

// E2E only: --browseokay-enable-agent-channel starts the channel without
// writing the Local State pref, so automation never mutates the user profile.
bool AgentChannelEnabledBySwitch() {
  return base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kBrowseokayEnableAgentChannel);
}

// --browseokay-agent-sock=<path> isolates concurrent E2E runs. Empty means the
// default per-user socket (AgentChannelServer::Start falls back to it).
base::FilePath AgentChannelSocketPath() {
  return base::CommandLine::ForCurrentProcess()->GetSwitchValuePath(
      switches::kBrowseokayAgentSock);
}

}  // namespace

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
  // Default on so local CLI / AI agents can connect out of the box;
  // users can disable it in Settings -> System.
  registry->RegisterBooleanPref(kAgentChannelEnabledPref, true);
  RegisterShellLocalStatePrefs(registry);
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
      AgentChannelEnabledBySwitch() ||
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
    if (!server_->Start(AgentChannelSocketPath())) {
      LOG(ERROR) << "browseokay: AgentChannelServer failed to start";
    }
    return;
  }
  // Off: drop listeners. Stop() unlinks whichever socket path it bound, so a
  // custom --browseokay-agent-sock path never touches another instance.
  server_->Stop();
}

void BrowseokayAgentService::Stop() {
  BrowseokayHarnessManager::GetInstance()->StopAll();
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
