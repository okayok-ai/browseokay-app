// Copyright 2026 Okayok AI
// Phase 1: Unix domain AgentChannel listener + accept loop (design §5.2).
// Transport differs from ego mach/Mojo; agent-facing JSON matches Helper protocol.

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CHANNEL_SERVER_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CHANNEL_SERVER_H_

#include <memory>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/browseokay/agent/ego_command_dispatcher.h"
#include "net/socket/unix_domain_server_socket_posix.h"

namespace net {
class StreamSocket;
}  // namespace net

namespace browseokay {

class AgentConnection;

class AgentChannelServer {
 public:
  // |connection_count_changed| runs on the IO thread with the live count.
  explicit AgentChannelServer(
      base::RepeatingCallback<void(int)> connection_count_changed);
  ~AgentChannelServer();

  AgentChannelServer(const AgentChannelServer&) = delete;
  AgentChannelServer& operator=(const AgentChannelServer&) = delete;

  // Returns the default socket path (~/Library/Application Support/Browseokay/agent.sock on Mac).
  static base::FilePath DefaultSocketPath();

  // Start listening. Empty |socket_path| uses DefaultSocketPath().
  // Phase 1: starts whenever Browseokay runs (ego-like always-on helper channel).
  // Settings toggle (design default-off) deferred to Phase 2 discussion.
  bool Start(const base::FilePath& socket_path);
  void Stop();

  // Drop every accepted agent. The listener stays up.
  void DisconnectAll();

  bool is_running() const { return running_; }
  const base::FilePath& socket_path() const { return socket_path_; }

 private:
  static bool AuthenticatePeer(
      const net::UnixDomainServerSocket::Credentials& credentials);

  bool EnsureSocketDirectory(const base::FilePath& socket_path);
  void DoAccept();
  void OnAccept(int result);
  void PruneClosedConnections();
  void OnConnectionClosed();
  int ConnectionCount() const;
  void NotifyConnectionCount();

  bool running_ = false;
  base::FilePath socket_path_;
  std::unique_ptr<net::UnixDomainServerSocket> listen_socket_;
  std::unique_ptr<net::StreamSocket> accepted_socket_;
  EgoCommandDispatcher dispatcher_;
  std::vector<scoped_refptr<AgentConnection>> connections_;
  base::RepeatingCallback<void(int)> connection_count_changed_;

  base::WeakPtrFactory<AgentChannelServer> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_AGENT_CHANNEL_SERVER_H_
