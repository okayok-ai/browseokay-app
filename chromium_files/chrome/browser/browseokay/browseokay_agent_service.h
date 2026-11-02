// Copyright 2026 Okayok AI
// Process-lifetime holder for AgentChannelServer (started from browser main).

#ifndef CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_

#include <memory>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"
#include "components/prefs/pref_change_registrar.h"

namespace base {
class Thread;
}

class PrefRegistrySimple;

namespace browseokay {

// design §5.2: local-state master switch. Default off. When false the
// AgentChannel socket is not listening, so an agent cannot attach.
inline constexpr char kAgentChannelEnabledPref[] =
    "browseokay.agent_channel.enabled";

void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

class AgentChannelServer;

class BrowseokayAgentService {
 public:
  static BrowseokayAgentService* GetInstance();

  BrowseokayAgentService(const BrowseokayAgentService&) = delete;
  BrowseokayAgentService& operator=(const BrowseokayAgentService&) = delete;

  // Starts the IO thread and applies the master switch. Safe to call
  // multiple times from the UI thread. The socket listens only while
  // kAgentChannelEnabledPref is true.
  void Start();
  void Stop();

  // Live agent sockets. UI thread. One toolbar click drops them all; the
  // master switch is what stops the listener.
  int connection_count() const { return connection_count_; }
  base::CallbackListSubscription AddConnectionCountCallback(
      base::RepeatingCallback<void(int)> callback);
  void DisconnectAllAgents();

  // Task runner for the AgentChannel IO thread (socket accept/read/write).
  // Null if the channel is not running.
  scoped_refptr<base::SingleThreadTaskRunner> io_task_runner() const;

 private:
  friend class base::NoDestructor<BrowseokayAgentService>;
  BrowseokayAgentService();
  ~BrowseokayAgentService();

  void OnPrefChanged();
  void ApplyOnIOThread(bool enabled);
  void StopOnIOThread();
  void DisconnectAllOnIOThread();
  void NoteConnectionCount(int count);

  PrefChangeRegistrar pref_registrar_;
  int connection_count_ = 0;
  base::RepeatingCallbackList<void(int)> connection_count_callbacks_;
  std::unique_ptr<base::Thread> io_thread_;
  // Created/destroyed only on |io_thread_|.
  std::unique_ptr<AgentChannelServer> server_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_
