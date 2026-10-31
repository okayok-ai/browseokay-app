// Copyright 2026 Okayok AI
// Process-lifetime holder for AgentChannelServer (started from browser main).

#ifndef CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"

namespace base {
class Thread;
}

namespace browseokay {

class AgentChannelServer;

class BrowseokayAgentService {
 public:
  static BrowseokayAgentService* GetInstance();

  BrowseokayAgentService(const BrowseokayAgentService&) = delete;
  BrowseokayAgentService& operator=(const BrowseokayAgentService&) = delete;

  // Starts the AgentChannel accept loop on a dedicated IO thread.
  // Safe to call multiple times from the UI thread.
  void Start();
  void Stop();

  // Task runner for the AgentChannel IO thread (socket accept/read/write).
  // Null if the channel is not running.
  scoped_refptr<base::SingleThreadTaskRunner> io_task_runner() const;

 private:
  friend class base::NoDestructor<BrowseokayAgentService>;
  BrowseokayAgentService();
  ~BrowseokayAgentService();

  void StartOnIOThread();
  void StopOnIOThread();

  std::unique_ptr<base::Thread> io_thread_;
  // Created/destroyed only on |io_thread_|.
  std::unique_ptr<AgentChannelServer> server_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_BROWSEOKAY_AGENT_SERVICE_H_
