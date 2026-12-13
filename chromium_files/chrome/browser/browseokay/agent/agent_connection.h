// Copyright 2026 Okayok AI
// Phase 1: one AgentChannel connection — newline JSON per design §5.2.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CONNECTION_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CONNECTION_H_

#include <atomic>
#include <deque>
#include <memory>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "base/values.h"
#include "chrome/browser/browseokay/agent/ego_command_dispatcher.h"
#include "chrome/browser/browseokay/cdp/space_devtools_client.h"

namespace net {
class StreamSocket;
class IOBuffer;
class DrainableIOBuffer;
}  // namespace net

namespace browseokay {

class Space;

// RefCountedThreadSafe: socket I/O on AgentChannel IO thread; Profile/Space/CDP
// on UI. Tasks capture scoped_refptr to keep |this| alive across hops.
class AgentConnection : public base::RefCountedThreadSafe<AgentConnection>,
                        public SpaceDevToolsClient::Sink {
 public:
  static scoped_refptr<AgentConnection> Create(
      std::unique_ptr<net::StreamSocket> socket,
      scoped_refptr<base::SingleThreadTaskRunner> io_runner);

  void Start();
  void Close();

  // IO thread. Invoked once, after Close() marks the connection closed.
  void SetClosedCallback(base::RepeatingClosure callback);

  bool is_closed() const { return closed_.load(std::memory_order_acquire); }

  // SpaceDevToolsClient::Sink (DevTools delivers on UI):
  void OnCdpMessage(const std::string& json) override;

 private:
  friend class base::RefCountedThreadSafe<AgentConnection>;

  AgentConnection(std::unique_ptr<net::StreamSocket> socket,
                  scoped_refptr<base::SingleThreadTaskRunner> io_runner);
  ~AgentConnection() override;

  void DoRead();
  void OnRead(int result);
  void HandleLine(const std::string& line);
  void HandleLineOnUI(const std::string& line);
  void HandleCdpOnUI(const std::string& cdp_json);
  void PushCdpErrOnIO(const std::string& message, const std::string& code);
  void SendErrorOnUI(int request_id,
                     const std::string& message,
                     const std::string& error_code);
  void EnqueueWriteOnIO(std::string line);
  void OnRequestFinishedOnIO();
  void BindToSpaceOnUI(Space* space);
  void UnbindFromSpaceOnUI();
  void CleanupOnUI();
  void PushBrowserEventOnUI(const std::string& reason,
                            const base::DictValue& context);
  void EnqueueWrite(std::string line);
  void PumpWrite();
  void OnWriteComplete(int result);

  std::unique_ptr<net::StreamSocket> socket_;
  EgoCommandDispatcher dispatcher_;
  scoped_refptr<base::SingleThreadTaskRunner> io_runner_;
  // UI thread only. Weak so closeTaskSpace/deleteSpaces/window close can
  // erase the Space without leaving this connection with a dangling pointer.
  // UnbindFromSpaceOnUI no-ops when the Space is gone (its sink list is gone
  // with it); the connection never dereferences a weak pointer that is null.
  base::WeakPtr<Space> bound_space_;
  bool bound_for_recording_ = false;
  base::CallbackListSubscription browser_events_subscription_;
  std::string read_pending_;
  scoped_refptr<net::IOBuffer> read_buffer_;
  std::deque<std::string> write_queue_;
  scoped_refptr<net::DrainableIOBuffer> write_buffer_;
  bool writing_ = false;
  int in_flight_requests_ = 0;
  // Peer half-closed (read returned 0). Writes still flush before Close().
  bool read_eof_ = false;
  // Read on the IO thread, written by Close() which may run on either thread.
  std::atomic<bool> closed_{false};
  base::RepeatingClosure closed_callback_;

  // WeakPtr only used on the IO thread (factory constructed there via Start).
  base::WeakPtrFactory<AgentConnection> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CONNECTION_H_
