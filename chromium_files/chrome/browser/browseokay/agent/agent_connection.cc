// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/agent_connection.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/browseokay/agent/browser_event_hub.h"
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
// Same 16 MB cap on both ends of the channel. A longer unterminated line is a
// protocol violation: close instead of growing |read_pending_| without bound.
constexpr size_t kMaxLineBytes = 16 * 1024 * 1024;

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
    scoped_refptr<base::SingleThreadTaskRunner> io_runner) {
  return base::WrapRefCounted(
      new AgentConnection(std::move(socket), std::move(io_runner)));
}

AgentConnection::AgentConnection(
    std::unique_ptr<net::StreamSocket> socket,
    scoped_refptr<base::SingleThreadTaskRunner> io_runner)
    : socket_(std::move(socket)), io_runner_(std::move(io_runner)) {}

AgentConnection::~AgentConnection() {
  // Deliberately does not touch |bound_space_|: Close() unbinds the sink on
  // the UI thread and the Space (WeakPtr) may already be gone. The socket is
  // reset in Close() on the IO thread.
}

void AgentConnection::Start() {
  DoRead();
}

void AgentConnection::SetClosedCallback(base::RepeatingClosure callback) {
  closed_callback_ = std::move(callback);
}

void AgentConnection::Close() {
  if (closed_.exchange(true)) {
    return;
  }
  if (closed_callback_) {
    closed_callback_.Run();
  }
  // Unbind the CDP sink on the owning thread. The posted task holds a ref, so
  // the connection outlives the unbind even if the server drops its vector.
  scoped_refptr<AgentConnection> self(this);
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(&AgentConnection::CleanupOnUI, std::move(self)));
  write_queue_.clear();
  write_buffer_.reset();
  writing_ = false;
  if (socket_) {
    // Destroy the socket on this IO thread; pending read/write callbacks are
    // dropped with it. ~AgentConnection then never owns a live socket.
    socket_->Disconnect();
    socket_.reset();
  }
}

void AgentConnection::BindToSpaceOnUI(Space* space) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (bound_space_.get() == space) {
    return;
  }
  UnbindFromSpaceOnUI();
  if (!space) {
    return;
  }
  bound_space_ = space->GetWeakPtr();
  bound_for_recording_ = space->user_recording() && !space->IsAssignedToAgent();
  bound_space_->devtools_client().BindSink(this);
}

void AgentConnection::UnbindFromSpaceOnUI() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  // Null when the Space was erased before this task ran; its sink list died
  // with the Space, so there is nothing left to unbind.
  if (!bound_space_) {
    bound_for_recording_ = false;
    return;
  }
  if (bound_for_recording_) {
    bound_space_->SetUserRecording(false);
    bound_for_recording_ = false;
  }
  bound_space_->devtools_client().UnbindSink(this);
  bound_space_.reset();
}

void AgentConnection::CleanupOnUI() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  browser_events_subscription_ = {};
  UnbindFromSpaceOnUI();
}

void AgentConnection::PushBrowserEventOnUI(const std::string& reason,
                                           const base::DictValue& context) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (is_closed() || !io_runner_) {
    return;
  }
  base::DictValue push;
  push.Set("event", "browser.contextChanged");
  push.Set("reason", reason);
  push.Set("ts", static_cast<double>(
                     base::Time::Now().InMillisecondsSinceUnixEpoch()));
  push.Set("data", context.Clone());
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(push)), &out);
  EnqueueWriteOnIO(std::move(out));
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
            if (!self || self->is_closed()) {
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

void AgentConnection::SendErrorOnUI(int request_id,
                                    const std::string& message,
                                    const std::string& error_code) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  base::DictValue err;
  err.Set("message", message);
  err.Set("error_code", error_code);
  base::DictValue response;
  response.Set("id", request_id);
  response.Set("e", std::move(err));
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(response)), &out);
  EnqueueWriteOnIO(std::move(out));
}

void AgentConnection::EnqueueWriteOnIO(std::string line) {
  scoped_refptr<AgentConnection> self(this);
  io_runner_->PostTask(
      FROM_HERE, base::BindOnce(&AgentConnection::EnqueueWrite,
                                std::move(self), std::move(line)));
}

void AgentConnection::OnRequestFinishedOnIO() {
  if (in_flight_requests_ > 0) {
    --in_flight_requests_;
  }
  if (read_eof_ && !writing_ && write_queue_.empty() &&
      in_flight_requests_ == 0) {
    Close();
  }
}

void AgentConnection::HandleCdpOnUI(const std::string& cdp_json) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  scoped_refptr<AgentConnection> self(this);
  const std::optional<int> space_id = dispatcher_.selected_space_id();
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
  if (!space->user_recording()) {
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
  }

  BindToSpaceOnUI(space);
  SpaceCdpResult routed = HandleSpaceCdpMessage(*space, cdp_json, this);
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
  if (is_closed() || !socket_) {
    return;
  }
  read_buffer_ = base::MakeRefCounted<net::IOBufferWithSize>(kReadBufferSize);
  // Socket ownership is released in Close() on this thread, which drops any
  // pending completion before it can run; see also ~AgentConnection.
  int rv = socket_->Read(
      read_buffer_.get(), kReadBufferSize,
      base::BindOnce(&AgentConnection::OnRead, base::Unretained(this)));
  if (rv != net::ERR_IO_PENDING) {
    OnRead(rv);
  }
}

void AgentConnection::OnRead(int result) {
  if (is_closed()) {
    return;
  }
  if (result == 0) {
    // Peer half-closed (shutdown(SHUT_WR)). Keep the write side alive until
    // every in-flight UI request and queued response finishes, then close.
    read_eof_ = true;
    if (!writing_ && write_queue_.empty() && in_flight_requests_ == 0) {
      Close();
    }
    return;
  }
  if (result < 0) {
    Close();
    return;
  }
  read_pending_.append(read_buffer_->data(), static_cast<size_t>(result));
  size_t newline;
  while ((newline = read_pending_.find('\n')) != std::string::npos) {
    std::string line = read_pending_.substr(0, newline);
    read_pending_.erase(0, newline + 1);
    if (line.size() > kMaxLineBytes) {
      LOG(ERROR) << "browseokay AgentChannel: line exceeds " << kMaxLineBytes
                 << " bytes, closing";
      Close();
      return;
    }
    if (!line.empty()) {
      HandleLine(line);
    }
  }
  if (read_pending_.size() > kMaxLineBytes) {
    LOG(ERROR) << "browseokay AgentChannel: unterminated line exceeds "
               << kMaxLineBytes << " bytes, closing";
    Close();
    return;
  }
  DoRead();
}

void AgentConnection::HandleLine(const std::string& line) {
  ++in_flight_requests_;
  scoped_refptr<AgentConnection> self(this);
  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(&AgentConnection::HandleLineOnUI, std::move(self), line));
}

void AgentConnection::HandleLineOnUI(const std::string& line) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  struct RequestFinishGuard {
    explicit RequestFinishGuard(scoped_refptr<AgentConnection> c)
        : conn(std::move(c)) {}
    RequestFinishGuard(RequestFinishGuard&&) = default;
    ~RequestFinishGuard() {
      if (conn && conn->io_runner_) {
        conn->io_runner_->PostTask(
            FROM_HERE, base::BindOnce(&AgentConnection::OnRequestFinishedOnIO,
                                      std::move(conn)));
      }
    }
    scoped_refptr<AgentConnection> conn;
  };
  RequestFinishGuard finish_guard(scoped_refptr<AgentConnection>(this));

  if (is_closed()) {
    return;
  }
  auto parsed = base::JSONReader::ReadAndReturnValueWithError(
      line, base::JSON_PARSE_RFC);
  // A line that is not a JSON object cannot carry a request id, so there is
  // nothing to answer; log and drop (the helper times the request out).
  if (!parsed.has_value() || !parsed->is_dict()) {
    VLOG(1) << "browseokay AgentChannel: dropping non-object line";
    return;
  }
  const base::DictValue& dict = parsed->GetDict();

  const std::optional<int> id = dict.FindInt("id");
  if (dict.contains("space") && !dict.FindInt("space").has_value()) {
    if (id.has_value()) {
      SendErrorOnUI(*id, "space must be an integer",
                    ego_errors::kInvalidArgument);
    } else {
      VLOG(1) << "browseokay AgentChannel: non-integer space, no id to answer";
    }
    return;
  }
  dispatcher_.SetSelectedSpaceId(dict.FindInt("space"));
  if (const std::string* cdp = dict.FindString("cdp")) {
    HandleCdpOnUI(*cdp);
    return;
  }
  if (dict.contains("cdp")) {
    if (id.has_value()) {
      SendErrorOnUI(*id, "cdp must be a JSON string",
                    ego_errors::kInvalidArgument);
    }
    return;
  }

  if (!id.has_value()) {
    VLOG(1) << "browseokay AgentChannel: request missing integer id";
    return;
  }
  const std::string* method = dict.FindString("m");
  if (!method) {
    SendErrorOnUI(*id, "Missing method", ego_errors::kInvalidArgument);
    return;
  }
  if (dict.contains("p") && !dict.FindList("p")) {
    SendErrorOnUI(*id, "params must be an array", ego_errors::kInvalidArgument);
    return;
  }

  const base::ListValue* params = dict.FindList("p");
  base::ListValue empty;
  const base::ListValue& args = params ? *params : empty;
  const int request_id = *id;
  const std::string method_name = *method;

  auto reply = base::BindOnce(
      [](scoped_refptr<AgentConnection> self, RequestFinishGuard /*guard*/,
         int request_id, base::Value result) {
        if (!self || self->is_closed()) {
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
        self->EnqueueWriteOnIO(std::move(out));
      },
      scoped_refptr<AgentConnection>(this), std::move(finish_guard),
      request_id);

  if (method_name == "subscribeBrowserEvents") {
    base::DictValue opts;
    if (!args.empty() && args[0].is_dict()) {
      opts = args[0].GetDict().Clone();
    }
    if (!browser_events_subscription_) {
      browser_events_subscription_ = BrowserEventHub::GetInstance()->Subscribe(
          base::BindRepeating(&AgentConnection::PushBrowserEventOnUI,
                              base::Unretained(this)));
    }
    base::DictValue res;
    res.Set("ok", true);
    res.Set("subscribed", true);
    res.Set("snapshot", SpaceService::GetInstance()->GetActiveBrowserContext(
                            std::nullopt, opts));
    std::move(reply).Run(base::Value(std::move(res)));
    return;
  }
  if (method_name == "unsubscribeBrowserEvents") {
    browser_events_subscription_ = {};
    base::DictValue res;
    res.Set("ok", true);
    res.Set("subscribed", false);
    std::move(reply).Run(base::Value(std::move(res)));
    return;
  }

  if (EgoCommandDispatcher::IsAsyncMethod(method_name)) {
    dispatcher_.DispatchAsync(method_name, args, std::move(reply));
    return;
  }
  std::move(reply).Run(dispatcher_.Dispatch(method_name, args));
}

void AgentConnection::EnqueueWrite(std::string line) {
  if (is_closed()) {
    return;
  }
  line.push_back('\n');
  write_queue_.push_back(std::move(line));
  PumpWrite();
}

void AgentConnection::PumpWrite() {
  if (is_closed() || writing_ || !socket_) {
    return;
  }
  if (write_queue_.empty()) {
    if (read_eof_ && in_flight_requests_ == 0) {
      Close();
    }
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
  if (is_closed()) {
    writing_ = false;
    return;
  }
  if (result <= 0) {
    // A failed write or a zero-byte write with bytes remaining: the socket is
    // unusable, so drop the queue and close instead of spinning.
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
