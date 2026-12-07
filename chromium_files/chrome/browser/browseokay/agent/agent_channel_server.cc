// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/agent_channel_server.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <unistd.h>

#include <utility>

#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/posix/eintr_wrapper.h"
#include "build/build_config.h"  // BUILDFLAG(IS_MAC), IS_POSIX
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/browseokay/agent/agent_connection.h"
#include "net/base/net_errors.h"
#include "net/socket/stream_socket.h"

#if BUILDFLAG(IS_POSIX)
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#endif

namespace browseokay {
namespace {

constexpr int kListenBacklog = 128;

}  // namespace

AgentChannelServer::AgentChannelServer(
    base::RepeatingCallback<void(int)> connection_count_changed)
    : connection_count_changed_(std::move(connection_count_changed)) {}

AgentChannelServer::~AgentChannelServer() {
  Stop();
}

// static
base::FilePath AgentChannelServer::DefaultSocketPath() {
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return base::FilePath();
  }
#if BUILDFLAG(IS_MAC)
  return home.Append("Library")
      .Append("Application Support")
      .Append("Browseokay")
      .Append("agent.sock");
#else
  // Windows named-pipe path is owned by the parallel Windows track.
  return home.Append(".browseokay").Append("agent.sock");
#endif
}

// static
bool AgentChannelServer::AuthenticatePeer(
    const net::UnixDomainServerSocket::Credentials& credentials) {
  // design §5.2: getpeereid / peer uid must match this process.
  return credentials.user_id == getuid();
}

bool AgentChannelServer::EnsureSocketDirectory(
    const base::FilePath& socket_path) {
  const base::FilePath dir = socket_path.DirName();
  if (!base::CreateDirectory(dir)) {
    LOG(ERROR) << "browseokay AgentChannel: failed to create " << dir;
    return false;
  }
#if BUILDFLAG(IS_POSIX)
  if (dir == DefaultSocketPath().DirName() &&
      HANDLE_EINTR(chmod(dir.value().c_str(), 0700)) != 0) {
    PLOG(ERROR) << "browseokay AgentChannel: chmod 0700 failed for " << dir;
    return false;
  }
  struct stat st {};
  if (lstat(socket_path.value().c_str(), &st) == 0) {
    if (!S_ISSOCK(st.st_mode)) {
      LOG(ERROR) << "browseokay AgentChannel: refusing to overwrite non-socket "
                 << socket_path;
      return false;
    }
    int probe = socket(AF_UNIX, SOCK_STREAM, 0);
    if (probe >= 0) {
      sockaddr_un addr {};
      addr.sun_family = AF_UNIX;
      const std::string& p = socket_path.value();
      if (p.size() < sizeof(addr.sun_path)) {
        base::span<char> dest(addr.sun_path);
        std::ranges::copy(p, dest.begin());
        dest[p.size()] = '\0';
        const int flags = fcntl(probe, F_GETFL, 0);
        if (flags >= 0) {
          fcntl(probe, F_SETFL, flags | O_NONBLOCK);
        }
        const int cr = connect(probe, reinterpret_cast<sockaddr*>(&addr),
                               sizeof(addr));
        if (cr == 0 || errno == EINPROGRESS) {
          close(probe);
          LOG(ERROR) << "browseokay AgentChannel: another instance already "
                        "listening on "
                     << socket_path;
          return false;
        }
      }
      close(probe);
    }
    base::DeleteFile(socket_path);
  }
#else
  base::DeleteFile(socket_path);
#endif
  return true;
}

bool AgentChannelServer::Start(const base::FilePath& socket_path) {
  if (running_) {
    return true;
  }

  const base::FilePath target_path =
      socket_path.empty() ? DefaultSocketPath() : socket_path;
  if (target_path.empty()) {
    LOG(ERROR) << "browseokay AgentChannel: empty socket path";
    return false;
  }
  if (!EnsureSocketDirectory(target_path)) {
    return false;
  }

  listen_socket_ = std::make_unique<net::UnixDomainServerSocket>(
      base::BindRepeating(&AgentChannelServer::AuthenticatePeer),
      /*use_abstract_namespace=*/false);
  const int rv =
      listen_socket_->BindAndListen(target_path.value(), kListenBacklog);
  if (rv != net::OK) {
    LOG(ERROR) << "browseokay AgentChannel: BindAndListen(" << target_path
               << ") failed: " << net::ErrorToString(rv);
    listen_socket_.reset();
    return false;
  }

  socket_path_ = target_path;
  owns_socket_file_ = true;

#if BUILDFLAG(IS_POSIX)
  // Socket file itself: owner-only access.
  HANDLE_EINTR(chmod(socket_path_.value().c_str(), 0600));
#endif

  running_ = true;
  VLOG(1) << "browseokay AgentChannel listening on " << socket_path_;
  DoAccept();
  return true;
}

void AgentChannelServer::Stop() {
  running_ = false;
  weak_factory_.InvalidateWeakPtrs();
  // Close() instead of dropping refs: each close posts a UI-thread unbind that
  // holds its own ref, so SpaceDevToolsClient sinks are removed on the UI
  // thread and no connection is destroyed with a live sink (kernel fix C2).
  std::vector<scoped_refptr<AgentConnection>> open;
  open.swap(connections_);
  for (const auto& connection : open) {
    if (connection) {
      connection->Close();
    }
  }
  NotifyConnectionCount();
  accepted_socket_.reset();
  listen_socket_.reset();
  if (owns_socket_file_ && !socket_path_.empty()) {
    base::DeleteFile(socket_path_);
  }
  owns_socket_file_ = false;
}

void AgentChannelServer::DisconnectAll() {
  std::vector<scoped_refptr<AgentConnection>> open;
  open.swap(connections_);
  for (const auto& connection : open) {
    if (connection) {
      connection->Close();
    }
  }
  NotifyConnectionCount();
}

int AgentChannelServer::ConnectionCount() const {
  int count = 0;
  for (const auto& connection : connections_) {
    if (connection && !connection->is_closed()) {
      ++count;
    }
  }
  return count;
}

void AgentChannelServer::NotifyConnectionCount() {
  if (connection_count_changed_) {
    connection_count_changed_.Run(ConnectionCount());
  }
}

void AgentChannelServer::OnConnectionClosed() {
  NotifyConnectionCount();
}

void AgentChannelServer::DoAccept() {
  if (!running_ || !listen_socket_) {
    return;
  }
  accepted_socket_.reset();
  int rv = listen_socket_->Accept(
      &accepted_socket_,
      base::BindOnce(&AgentChannelServer::OnAccept,
                     weak_factory_.GetWeakPtr()));
  if (rv != net::ERR_IO_PENDING) {
    OnAccept(rv);
  }
}

void AgentChannelServer::OnAccept(int result) {
  if (!running_) {
    return;
  }
  if (result == net::OK && accepted_socket_) {
    scoped_refptr<AgentConnection> connection = AgentConnection::Create(
        std::move(accepted_socket_),
        base::SingleThreadTaskRunner::GetCurrentDefault());
    connection->SetClosedCallback(base::BindRepeating(
        &AgentChannelServer::OnConnectionClosed, weak_factory_.GetWeakPtr()));
    connection->Start();
    connections_.push_back(std::move(connection));
    NotifyConnectionCount();
  } else if (result != net::OK) {
    VLOG(1) << "browseokay AgentChannel: Accept failed: "
            << net::ErrorToString(result);
  }
  PruneClosedConnections();
  DoAccept();
}

void AgentChannelServer::PruneClosedConnections() {
  std::erase_if(connections_, [](const scoped_refptr<AgentConnection>& c) {
    return !c || c->is_closed();
  });
}

}  // namespace browseokay
