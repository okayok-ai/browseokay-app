// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/agent_connection.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/agent/ego_messages.h"
#include "chrome/browser/browseokay/cdp/space_cdp_router.h"
#include "chrome/browser/browseokay/cdp/space_devtools_client.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "content/public/browser/browser_thread.h"
#include "net/base/io_buffer.h"
#include "net/base/net_errors.h"
#include "net/socket/stream_socket.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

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

// static
scoped_refptr<AgentConnection> AgentConnection::Create(
    std::unique_ptr<net::StreamSocket> socket,
    EgoCommandDispatcher* dispatcher,
    scoped_refptr<base::SingleThreadTaskRunner> io_runner) {
  return base::WrapRefCounted(
      new AgentConnection(std::move(socket), dispatcher, std::move(io_runner)));
}

AgentConnection::AgentConnection(
    std::unique_ptr<net::StreamSocket> socket,
    EgoCommandDispatcher* dispatcher,
    scoped_refptr<base::SingleThreadTaskRunner> io_runner)
    : socket_(std::move(socket)),
      dispatcher_(dispatcher),
      io_runner_(std::move(io_runner)) {}

AgentConnection::~AgentConnection() {
  // Prefer Close() on the IO thread before dropping the last ref.
  if (bound_space_) {
    bound_space_->devtools_client().UnbindSink(this);
    bound_space_ = nullptr;
  }
}

void AgentConnection::Start() {
  DoRead();
}

void AgentConnection::SetClosedCallback(base::RepeatingClosure callback) {
  closed_callback_ = std::move(callback);
}

void AgentConnection::Close() {
  if (closed_) {
    return;
  }
  closed_ = true;
  if (closed_callback_) {
    closed_callback_.Run();
  }
  scoped_refptr<AgentConnection> self(this);
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(&AgentConnection::UnbindFromSpaceOnUI, std::move(self)));
  write_queue_.clear();
  write_buffer_.reset();
  if (socket_) {
    socket_->Disconnect();
  }
}

void AgentConnection::BindToSpaceOnUI(Space* space) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (bound_space_ == space) {
    return;
  }
  UnbindFromSpaceOnUI();
  bound_space_ = space;
  if (bound_space_) {
    bound_space_->devtools_client().BindSink(this);
  }
}

void AgentConnection::UnbindFromSpaceOnUI() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!bound_space_) {
    return;
  }
  bound_space_->devtools_client().UnbindSink(this);
  bound_space_ = nullptr;
}

void AgentConnection::OnCdpMessage(const std::string& json) {
  if (!io_runner_) {
    return;
  }
  scoped_refptr<AgentConnection> self(this);
  io_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](scoped_refptr<AgentConnection> self, std::string json) {
            if (!self || self->closed_) {
              return;
            }
            base::DictValue push;
            push.Set("cdp", std::move(json));
            std::string out;
            base::JSONWriter::Write(base::Value(std::move(push)), &out);
            self->EnqueueWrite(std::move(out));
          },
          std::move(self), json));
}

void AgentConnection::PushCdpErrOnIO(const std::string& message,
                                     const std::string& code) {
  base::ListValue err;
  err.Append(message);
  err.Append(code);
  base::DictValue push;
  push.Set("cdpErr", std::move(err));
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(push)), &out);
  EnqueueWrite(std::move(out));
}

void AgentConnection::HandleCdpOnUI(const std::string& cdp_json) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  scoped_refptr<AgentConnection> self(this);
  const std::optional<int> space_id = dispatcher_->selected_space_id();
  if (!space_id.has_value()) {
    io_runner_->PostTask(
        FROM_HERE, base::BindOnce(&AgentConnection::PushCdpErrOnIO, self,
                                  std::string(kEgoCdpNotSelected),
                                  std::string(ego_errors::kTaskSpaceNotSelected)));
    return;
  }
  Space* space = SpaceService::GetInstance()->FindSpace(*space_id);
  if (!space || !space->browser()) {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&AgentConnection::PushCdpErrOnIO, self,
                       std::string(kEgoCdpNotFound),
                       std::string(ego_errors::kTaskSpaceNotFound)));
    return;
  }
  if (space->user_in_control() && space->IsAssignedToAgent()) {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&AgentConnection::PushCdpErrOnIO, self,
                       std::string(kEgoCdpUserInControl),
                       std::string(ego_errors::kTaskSpaceUserInControl)));
    return;
  }
  if (!space->IsAssignedToAgent()) {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&AgentConnection::PushCdpErrOnIO, self,
                       std::string(kEgoCdpInactive),
                       std::string(ego_errors::kTaskSpaceInactive)));
    return;
  }

  BindToSpaceOnUI(space);
  SpaceCdpResult routed = HandleSpaceCdpMessage(*space, cdp_json);
  if (!routed.ok) {
    io_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(
            &AgentConnection::PushCdpErrOnIO, self,
            routed.error_message.empty() ? "CDP send failed"
                                         : routed.error_message,
            routed.error_code.empty() ? std::string(ego_errors::kCdpSendFailed)
                                      : routed.error_code));
  }
}

void AgentConnection::DoRead() {
  if (closed_ || !socket_) {
    return;
  }
  read_buffer_ = base::MakeRefCounted<net::IOBufferWithSize>(kReadBufferSize);
  int rv = socket_->Read(
      read_buffer_.get(), kReadBufferSize,
      base::BindOnce(&AgentConnection::OnRead, base::Unretained(this)));
  // Keep |this| alive for the async read via an owning callback binding:
  // callers hold a scoped_refptr in AgentChannelServer::connections_.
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
  scoped_refptr<AgentConnection> self(this);
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(&AgentConnection::HandleLineOnUI, std::move(self), line));
}

void AgentConnection::HandleLineOnUI(const std::string& line) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (closed_) {
    return;
  }
  auto parsed = base::JSONReader::ReadAndReturnValueWithError(
      line, base::JSON_PARSE_RFC);
  if (!parsed.has_value() || !parsed->is_dict()) {
    VLOG(1) << "browseokay AgentChannel: invalid JSON line";
    return;
  }
  const base::DictValue& dict = parsed->GetDict();

  if (const std::string* cdp = dict.FindString("cdp")) {
    if (dict.FindInt("space").has_value()) {
      dispatcher_->SetSelectedSpaceId(dict.FindInt("space"));
    }
    HandleCdpOnUI(*cdp);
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

  const base::ListValue* params = dict.FindList("p");
  base::ListValue empty;
  const base::ListValue& args = params ? *params : empty;
  const int request_id = *id;
  const std::string method_name = *method;

  auto reply = base::BindOnce(
      [](scoped_refptr<AgentConnection> self, int request_id,
         base::Value result) {
        if (!self || self->closed_) {
          return;
        }
        base::DictValue response;
        response.Set("id", request_id);
        if (result.is_dict() &&
            result.GetDict().FindBool("__reject__").value_or(false)) {
          const base::DictValue& r = result.GetDict();
          base::DictValue err;
          err.Set("message",
                  r.FindString("message") ? *r.FindString("message") : "");
          err.Set("error_code", r.FindString("error_code")
                                    ? *r.FindString("error_code")
                                    : "");
          response.Set("e", std::move(err));
        } else {
          response.Set("r", std::move(result));
        }
        std::string out;
        base::JSONWriter::Write(base::Value(std::move(response)), &out);
        self->io_runner_->PostTask(
            FROM_HERE, base::BindOnce(&AgentConnection::EnqueueWrite,
                                      std::move(self), std::move(out)));
      },
      scoped_refptr<AgentConnection>(this), request_id);

  if (EgoCommandDispatcher::IsAsyncMethod(method_name)) {
    dispatcher_->DispatchAsync(method_name, args, std::move(reply));
    return;
  }
  std::move(reply).Run(dispatcher_->Dispatch(method_name, args));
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
      base::BindOnce(&AgentConnection::OnWriteComplete, base::Unretained(this)),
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
                       base::Unretained(this)),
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
