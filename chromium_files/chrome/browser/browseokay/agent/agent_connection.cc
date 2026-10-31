// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/agent_connection.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "net/base/io_buffer.h"
#include "net/base/net_errors.h"
#include "net/base/network_traffic_annotation.h"
#include "net/socket/stream_socket.h"

namespace browseokay {
namespace {

constexpr int kReadBufferSize = 64 * 1024;

net::NetworkTrafficAnnotationTag AgentChannelTrafficAnnotation() {
  return net::DefineNetworkTrafficAnnotation("browseokay_agent_channel", R"(
        semantics {
          sender: "Browseokay AgentChannel"
          description:
            "Local Unix-domain JSON responses for the Browseokay agent helper "
            "(ego-compatible globalThis.ego façade)."
          trigger: "An agent helper is connected to Browseokay."
          data: "ego.* command results and CDP error notices."
          destination: LOCAL
        }
        policy {
          cookies_allowed: NO
          setting: "Local IPC enabled while Browseokay AgentChannel is listening."
          policy_exception_justification: "Not a network request; local IPC only."
        })");
}

}  // namespace

AgentConnection::AgentConnection(std::unique_ptr<net::StreamSocket> socket,
                                 EgoCommandDispatcher* dispatcher)
    : socket_(std::move(socket)), dispatcher_(dispatcher) {}

AgentConnection::~AgentConnection() {
  Close();
}

void AgentConnection::Start() {
  DoRead();
}

void AgentConnection::Close() {
  if (closed_) {
    return;
  }
  closed_ = true;
  write_queue_.clear();
  write_buffer_.reset();
  if (socket_) {
    socket_->Disconnect();
  }
}

void AgentConnection::DoRead() {
  if (closed_ || !socket_) {
    return;
  }
  read_buffer_ = base::MakeRefCounted<net::IOBufferWithSize>(kReadBufferSize);
  int rv = socket_->Read(
      read_buffer_.get(), kReadBufferSize,
      base::BindOnce(&AgentConnection::OnRead, weak_factory_.GetWeakPtr()));
  if (rv != net::ERR_IO_PENDING) {
    OnRead(rv);
  }
}

void AgentConnection::OnRead(int result) {
  if (closed_) {
    return;
  }
  if (result <= 0) {
    Close();
    return;
  }
  read_pending_.append(read_buffer_->data(), static_cast<size_t>(result));
  size_t newline;
  while ((newline = read_pending_.find('\n')) != std::string::npos) {
    std::string line = read_pending_.substr(0, newline);
    read_pending_.erase(0, newline + 1);
    if (!line.empty()) {
      HandleLine(line);
    }
  }
  DoRead();
}

void AgentConnection::HandleLine(const std::string& line) {
  auto parsed = base::JSONReader::ReadAndReturnValueWithError(
      line, base::JSON_PARSE_RFC);
  if (!parsed.has_value() || !parsed->is_dict()) {
    VLOG(1) << "browseokay AgentChannel: invalid JSON line";
    return;
  }
  const base::Value::Dict& dict = parsed->GetDict();

  if (const std::string* cdp = dict.FindString("cdp")) {
    if (dict.FindInt("space").has_value()) {
      dispatcher_->SetSelectedSpaceId(dict.FindInt("space"));
    }
    base::Value::List err;
    err.Append("CDP router not implemented");
    err.Append(ego_errors::kCdpSendFailed);
    base::Value::Dict push;
    push.Set("cdpErr", std::move(err));
    std::string out;
    base::JSONWriter::Write(base::Value(std::move(push)), &out);
    EnqueueWrite(std::move(out));
    (void)cdp;
    return;
  }

  const std::optional<int> id = dict.FindInt("id");
  const std::string* method = dict.FindString("m");
  if (!id.has_value() || !method) {
    return;
  }
  if (dict.FindInt("space").has_value()) {
    dispatcher_->SetSelectedSpaceId(dict.FindInt("space"));
  }

  const base::Value::List* params = dict.FindList("p");
  base::Value::List empty;
  const base::Value::List& args = params ? *params : empty;
  base::Value result = dispatcher_->Dispatch(*method, args);

  base::Value::Dict response;
  response.Set("id", *id);
  if (result.is_dict() &&
      result.GetDict().FindBool("__reject__").value_or(false)) {
    const base::Value::Dict& r = result.GetDict();
    base::Value::Dict err;
    err.Set("message", r.FindString("message") ? *r.FindString("message") : "");
    err.Set("error_code",
            r.FindString("error_code") ? *r.FindString("error_code") : "");
    response.Set("e", std::move(err));
  } else {
    response.Set("r", std::move(result));
  }
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(response)), &out);
  EnqueueWrite(std::move(out));
}

void AgentConnection::EnqueueWrite(std::string line) {
  if (closed_) {
    return;
  }
  line.push_back('\n');
  write_queue_.push_back(std::move(line));
  PumpWrite();
}

void AgentConnection::PumpWrite() {
  if (closed_ || writing_ || write_queue_.empty() || !socket_) {
    return;
  }
  writing_ = true;
  auto string_buf =
      base::MakeRefCounted<net::StringIOBuffer>(std::move(write_queue_.front()));
  write_queue_.pop_front();
  write_buffer_ = base::MakeRefCounted<net::DrainableIOBuffer>(
      string_buf, string_buf->size());
  int rv = socket_->Write(
      write_buffer_.get(), write_buffer_->BytesRemaining(),
      base::BindOnce(&AgentConnection::OnWriteComplete,
                     weak_factory_.GetWeakPtr()),
      AgentChannelTrafficAnnotation());
  if (rv != net::ERR_IO_PENDING) {
    OnWriteComplete(rv);
  }
}

void AgentConnection::OnWriteComplete(int result) {
  if (closed_) {
    writing_ = false;
    return;
  }
  if (result < 0) {
    writing_ = false;
    Close();
    return;
  }
  write_buffer_->DidConsume(result);
  if (write_buffer_->BytesRemaining() > 0) {
    int rv = socket_->Write(
        write_buffer_.get(), write_buffer_->BytesRemaining(),
        base::BindOnce(&AgentConnection::OnWriteComplete,
                       weak_factory_.GetWeakPtr()),
        AgentChannelTrafficAnnotation());
    if (rv != net::ERR_IO_PENDING) {
      OnWriteComplete(rv);
    }
    return;
  }
  writing_ = false;
  write_buffer_.reset();
  PumpWrite();
}

}  // namespace browseokay
