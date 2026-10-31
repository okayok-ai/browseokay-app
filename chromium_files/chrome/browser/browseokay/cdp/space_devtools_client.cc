// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/cdp/space_devtools_client.h"

#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "url/gurl.h"

namespace browseokay {

SpaceDevToolsClient::SpaceDevToolsClient() = default;

SpaceDevToolsClient::~SpaceDevToolsClient() {
  ForceDetachAll();
}

void SpaceDevToolsClient::BindSink(Sink* sink) {
  if (sink) {
    sinks_.insert(sink);
  }
}

void SpaceDevToolsClient::UnbindSink(Sink* sink) {
  sinks_.erase(sink);
}

std::string SpaceDevToolsClient::AllocateSessionId() {
  return "BO-" + base::NumberToString(next_session_seq_++);
}

std::string SpaceDevToolsClient::SessionIdForHost(
    content::DevToolsAgentHost* host) const {
  if (!host) {
    return {};
  }
  for (const auto& [session_id, attached] : sessions_) {
    if (attached.get() == host) {
      return session_id;
    }
  }
  return {};
}

std::string SpaceDevToolsClient::AttachHost(
    scoped_refptr<content::DevToolsAgentHost> host) {
  if (!host) {
    return {};
  }
  // Reuse existing session for the same host (reconnect / second attach).
  const std::string existing = SessionIdForHost(host.get());
  if (!existing.empty()) {
    return existing;
  }
  if (!host->AttachClient(this)) {
    LOG(WARNING) << "browseokay CDP: AttachClient failed for " << host->GetId();
    return {};
  }
  const std::string session_id = AllocateSessionId();
  sessions_[session_id] = std::move(host);
  return session_id;
}

bool SpaceDevToolsClient::DetachSession(const std::string& session_id) {
  auto it = sessions_.find(session_id);
  if (it == sessions_.end()) {
    return false;
  }
  if (it->second) {
    it->second->DetachClient(this);
  }
  sessions_.erase(it);
  return true;
}

bool SpaceDevToolsClient::HasSession(const std::string& session_id) const {
  return sessions_.contains(session_id);
}

content::DevToolsAgentHost* SpaceDevToolsClient::HostForSession(
    const std::string& session_id) {
  auto it = sessions_.find(session_id);
  return it == sessions_.end() ? nullptr : it->second.get();
}

void SpaceDevToolsClient::DispatchToSession(const std::string& session_id,
                                            const std::string& json_message) {
  content::DevToolsAgentHost* host = HostForSession(session_id);
  if (!host) {
    return;
  }
  // Strip our root sessionId so the page host treats it as its primary session.
  // Child sessionIds (from Target.setAutoAttach flatten) stay in the payload.
  auto parsed = base::JSONReader::Read(json_message, base::JSON_PARSE_RFC);
  std::string to_send = json_message;
  if (parsed && parsed->is_dict()) {
    base::DictValue& dict = parsed->GetDict();
    const std::string* sid = dict.FindString("sessionId");
    if (sid && *sid == session_id) {
      dict.Remove("sessionId");
      if (!base::JSONWriter::Write(base::Value(std::move(dict)), &to_send)) {
        to_send = json_message;
      }
    }
  }
  host->DispatchProtocolMessage(this, base::as_byte_span(to_send));
}

void SpaceDevToolsClient::ForceDetachAll() {
  for (auto& [session_id, host] : sessions_) {
    if (host) {
      host->DetachClient(this);
    }
  }
  sessions_.clear();
}

void SpaceDevToolsClient::PushCdpJson(const std::string& json) {
  FanOut(json);
}

void SpaceDevToolsClient::FanOut(const std::string& json) {
  // Copy sinks in case a sink unbinds during delivery.
  std::vector<Sink*> copy;
  copy.reserve(sinks_.size());
  for (raw_ptr<Sink> sink : sinks_) {
    if (sink) {
      copy.push_back(sink.get());
    }
  }
  for (Sink* sink : copy) {
    sink->OnCdpMessage(json);
  }
}

void SpaceDevToolsClient::DispatchProtocolMessage(
    content::DevToolsAgentHost* agent_host,
    base::span<const uint8_t> message) {
  std::string json(reinterpret_cast<const char*>(message.data()),
                   message.size());
  const std::string root_session = SessionIdForHost(agent_host);
  auto parsed = base::JSONReader::Read(json, base::JSON_PARSE_RFC);
  if (parsed && parsed->is_dict()) {
    base::DictValue& dict = parsed->GetDict();
    // Child flat sessions already carry sessionId from content.
    if (!dict.FindString("sessionId") && !root_session.empty()) {
      dict.Set("sessionId", root_session);
      std::string wrapped;
      if (base::JSONWriter::Write(base::Value(std::move(dict)), &wrapped)) {
        FanOut(wrapped);
        return;
      }
    }
  }
  FanOut(json);
}

void SpaceDevToolsClient::AgentHostClosed(
    content::DevToolsAgentHost* agent_host) {
  const std::string session_id = SessionIdForHost(agent_host);
  if (!session_id.empty()) {
    sessions_.erase(session_id);
  }
}

bool SpaceDevToolsClient::MayAttachToURL(const GURL& url, bool is_webui) {
  // Local automation client — allow normal pages; deny chrome:// WebUI attach
  // unless needed (M1 navigation/keyboard use https pages).
  (void)url;
  return !is_webui;
}

bool SpaceDevToolsClient::IsTrusted() {
  return true;
}

bool SpaceDevToolsClient::MayReadLocalFiles() {
  return true;
}

bool SpaceDevToolsClient::MayWriteLocalFiles() {
  return true;
}

bool SpaceDevToolsClient::AllowUnsafeOperations() {
  return true;
}

std::string SpaceDevToolsClient::GetTypeForMetrics() {
  return "Other";
}

}  // namespace browseokay
