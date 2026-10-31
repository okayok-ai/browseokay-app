// Copyright 2026 Okayok AI
// Phase 1: one AgentChannel connection — newline JSON per design §5.2.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CONNECTION_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CONNECTION_H_

#include <deque>
#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/browseokay/agent/ego_command_dispatcher.h"
#include "chrome/browser/browseokay/cdp/space_devtools_client.h"

namespace net {
class StreamSocket;
class IOBuffer;
class DrainableIOBuffer;
}  // namespace net

namespace browseokay {

class Space;

class AgentConnection : public SpaceDevToolsClient::Sink {
 public:
  AgentConnection(std::unique_ptr<net::StreamSocket> socket,
                  EgoCommandDispatcher* dispatcher);
  ~AgentConnection() override;

  AgentConnection(const AgentConnection&) = delete;
  AgentConnection& operator=(const AgentConnection&) = delete;

  void Start();
  void Close();

  bool is_closed() const { return closed_; }

  // SpaceDevToolsClient::Sink:
  void OnCdpMessage(const std::string& json) override;

 private:
  void DoRead();
  void OnRead(int result);
  void HandleLine(const std::string& line);
  void HandleCdp(const std::string& cdp_json);
  void PushCdpErr(const std::string& message, const std::string& code);
  void BindToSpace(Space* space);
  void UnbindFromSpace();
  void EnqueueWrite(std::string line);
  void PumpWrite();
  void OnWriteComplete(int result);

  std::unique_ptr<net::StreamSocket> socket_;
  raw_ptr<EgoCommandDispatcher> dispatcher_;
  raw_ptr<Space> bound_space_ = nullptr;
  std::string read_pending_;
  scoped_refptr<net::IOBuffer> read_buffer_;
  std::deque<std::string> write_queue_;
  scoped_refptr<net::DrainableIOBuffer> write_buffer_;
  bool writing_ = false;
  bool closed_ = false;

  base::WeakPtrFactory<AgentConnection> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CONNECTION_H_
