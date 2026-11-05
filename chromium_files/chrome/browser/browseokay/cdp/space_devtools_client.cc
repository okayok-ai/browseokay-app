// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/cdp/space_devtools_client.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/task/sequenced_task_runner.h"

#include "base/containers/span.h"
#include "base/functional/bind.h"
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
  // Keep the sessions attached (dialogs outlive the helper) but orphan their
  // ownership so no message is ever delivered to the dead sink.
  std::erase_if(session_owners_,
                [sink](const auto& entry) { return entry.second == sink; });
}

SpaceDevToolsClient::Sink* SpaceDevToolsClient::OwnerForSession(
    const std::string& session_id) const {
  auto it = session_owners_.find(session_id);
  return it == session_owners_.end() ? nullptr : it->second.get();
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
    scoped_refptr<content::DevToolsAgentHost> host,
    Sink* owner) {
  if (!host) {
    return {};
  }
  const std::string existing = SessionIdForHost(host.get());
  if (!existing.empty()) {
    Sink* current_owner = OwnerForSession(existing);
    if (current_owner && current_owner != owner) {
      // One CDP session id cannot address two helpers; reject the second
      // attach instead of duplicating ids onto both connections.
      LOG(WARNING) << "browseokay CDP: target already attached by another "
                      "connection: "
                   << host->GetId();
      return {};
    }
    // Same owner re-attaching, or the previous owner disconnected: adopt it.
    if (owner) {
      session_owners_[existing] = owner;
    }
    return existing;
  }
  if (!host->AttachClient(this)) {
    LOG(WARNING) << "browseokay CDP: AttachClient failed for " << host->GetId();
    return {};
  }
  const std::string session_id = AllocateSessionId();
  sessions_[session_id] = std::move(host);
  if (owner) {
    session_owners_[session_id] = owner;
  }
  return session_id;
}

bool SpaceDevToolsClient::DetachSession(const std::string& session_id,
                                        Sink* requester) {
  auto it = sessions_.find(session_id);
  if (it == sessions_.end()) {
    return false;
  }
  Sink* owner = OwnerForSession(session_id);
  if (owner && owner != requester) {
    return false;
  }
  if (it->second) {
    it->second->DetachClient(this);
  }
  sessions_.erase(it);
  session_owners_.erase(session_id);
  ForgetChildSessions(session_id);
  return true;
}

bool SpaceDevToolsClient::HasSession(const std::string& session_id) const {
  return sessions_.contains(session_id);
}

bool SpaceDevToolsClient::IsSessionOwnedBy(const std::string& session_id,
                                           Sink* sink) const {
  Sink* owner = OwnerForSession(session_id);
  return !owner || owner == sink;
}

void SpaceDevToolsClient::NoteChildSession(
    const std::string& child_session_id,
    const std::string& root_session_id) {
  if (child_session_id.empty() || root_session_id.empty() ||
      child_session_id == root_session_id) {
    return;
  }
  child_session_to_root_[child_session_id] = root_session_id;
}

void SpaceDevToolsClient::ForgetChildSession(
    const std::string& child_session_id) {
  child_session_to_root_.erase(child_session_id);
  auto target = child_session_targets_.find(child_session_id);
  if (target != child_session_targets_.end()) {
    child_target_infos_.erase(target->second);
    child_session_targets_.erase(target);
  }
}

void SpaceDevToolsClient::ForgetChildSessions(
    const std::string& root_session_id) {
  std::vector<std::string> children;
  for (const auto& [child, root] : child_session_to_root_) {
    if (root == root_session_id) {
      children.push_back(child);
    }
  }
  for (const std::string& child : children) {
    ForgetChildSession(child);
  }
}

void SpaceDevToolsClient::AppendChildTargetInfos(base::ListValue* out) const {
  for (const auto& [target_id, info] : child_target_infos_) {
    out->Append(info.Clone());
  }
}

std::optional<base::DictValue> SpaceDevToolsClient::ChildTargetInfo(
    const std::string& target_id) const {
  auto it = child_target_infos_.find(target_id);
  if (it == child_target_infos_.end()) {
    return std::nullopt;
  }
  return it->second.Clone();
}

std::optional<std::string> SpaceDevToolsClient::ChildSessionForTarget(
    const std::string& target_id,
    Sink* requester) const {
  for (const auto& [session_id, session_target] : child_session_targets_) {
    if (session_target != target_id) {
      continue;
    }
    auto root = child_session_to_root_.find(session_id);
    if (root == child_session_to_root_.end() ||
        !IsSessionOwnedBy(root->second, requester)) {
      return std::nullopt;
    }
    return session_id;
  }
  return std::nullopt;
}

bool SpaceDevToolsClient::DispatchToChildSession(
    const std::string& session_id,
    const std::string& json_message,
    Sink* requester) {
  auto it = child_session_to_root_.find(session_id);
  if (it == child_session_to_root_.end()) {
    return false;
  }
  content::DevToolsAgentHost* host = HostForSession(it->second);
  if (!host || !IsSessionOwnedBy(it->second, requester)) {
    return false;
  }
  // Keep the child sessionId in the payload; content routes the command to
  // the nested DevToolsSession (this is what resumes a paused OOPIF).
  host->DispatchProtocolMessage(this, base::as_byte_span(json_message));
  return true;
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
    const std::string* method = dict.FindString("method");
    if (method && *method == "Page.enable") {
      // Replay before the renderer answers. An open modal blocks the page
      // agent, so the enable response may never arrive until the dialog is
      // handled — and the next invocation needs the opening event first.
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&SpaceDevToolsClient::ReplayOpenDialogs,
                         weak_factory_.GetWeakPtr(), session_id));
    }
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

void SpaceDevToolsClient::NoteDialogEvent(const std::string& session_id,
                                          const std::string& method,
                                          const std::string& json) {
  if (method == "Page.javascriptDialogOpening") {
    std::erase_if(open_dialogs_, [&](const OpenDialog& dialog) {
      return dialog.session_id == session_id;
    });
    open_dialogs_.push_back(OpenDialog{session_id, json});
    return;
  }
  if (method == "Page.javascriptDialogClosed") {
    std::erase_if(open_dialogs_, [&](const OpenDialog& dialog) {
      return dialog.session_id == session_id;
    });
  }
}

void SpaceDevToolsClient::ReplayOpenDialogs(const std::string& session_id) {
  // A dialog can be owned by a child session; deliver through its root owner.
  const auto child = child_session_to_root_.find(session_id);
  const std::string root_session_id =
      child == child_session_to_root_.end() ? session_id : child->second;
  for (const OpenDialog& dialog : open_dialogs_) {
    if (dialog.session_id == session_id) {
      Deliver(dialog.json, session_id, root_session_id);
    }
  }
}

void SpaceDevToolsClient::ForceDetachAll() {
  for (auto& [session_id, host] : sessions_) {
    if (host) {
      host->DetachClient(this);
    }
  }
  sessions_.clear();
  session_owners_.clear();
  child_session_to_root_.clear();
  child_target_infos_.clear();
  child_session_targets_.clear();
  open_dialogs_.clear();
}

void SpaceDevToolsClient::PushCdpJson(const std::string& json) {
  FanOut(json);
}

void SpaceDevToolsClient::PushCdpJsonToSink(Sink* sink,
                                            const std::string& json) {
  if (sink && sinks_.contains(sink)) {
    sink->OnCdpMessage(json);
  }
}

void SpaceDevToolsClient::Deliver(const std::string& json,
                                  const std::string& session_id,
                                  const std::string& root_session_id) {
  Sink* owner = OwnerForSession(session_id);
  if (!owner) {
    // Child frame sessions (content-allocated ids) belong to the owner of the
    // root session of the host that sent them.
    owner = OwnerForSession(root_session_id);
  }
  if (!owner) {
    // Orphaned session: the attachor is gone. Drop instead of broadcasting so
    // another connection cannot receive a foreign session's response.
    return;
  }
  owner->OnCdpMessage(json);
}

void SpaceDevToolsClient::SetAutomationSuppressed(const std::string& session_id,
                                                 bool suppressed) {
  if (suppressed) {
    automation_suppressed_.insert(session_id);
  } else {
    automation_suppressed_.erase(session_id);
  }
}

bool SpaceDevToolsClient::IsAutomationSuppressed(
    const std::string& session_id) const {
  return automation_suppressed_.contains(session_id);
}

void StripStackTraces(base::Value& value) {
  if (value.is_dict()) {
    base::DictValue& dict = value.GetDict();
    dict.Remove("stackTrace");
    for (auto [key, child] : dict) {
      StripStackTraces(child);
    }
  } else if (value.is_list()) {
    for (base::Value& child : value.GetList()) {
      StripStackTraces(child);
    }
  }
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
    const std::string session_id = [&] {
      if (const std::string* existing = dict.FindString("sessionId")) {
        return *existing;
      }
      return root_session;
    }();
    // Child flat sessions are allocated by content; remember child -> root so
    // inbound commands (e.g. Runtime.runIfWaitingForDebugger) can be routed
    // back. Attached/detached announcements also carry the child id.
    if (!session_id.empty() && session_id != root_session &&
        !sessions_.contains(session_id)) {
      NoteChildSession(session_id, root_session);
    }
    if (const std::string* method = dict.FindString("method")) {
      if (*method == "Target.targetInfoChanged") {
        // attachedToTarget fires before the OOPIF commits, so its url is
        // empty; the changed event carries the final url/title the SDK needs
        // for Target.getTargets lookups.
        const base::DictValue* params = dict.FindDict("params");
        const base::DictValue* info =
            params ? params->FindDict("targetInfo") : nullptr;
        const std::string* target_id = info ? info->FindString("targetId")
                                            : nullptr;
        const std::string* type = info ? info->FindString("type") : nullptr;
        if (target_id &&
            (child_target_infos_.contains(*target_id) ||
             (type && *type == content::DevToolsAgentHost::kTypeFrame))) {
          child_target_infos_[*target_id] = info->Clone();
        }
      } else if (*method == "Target.attachedToTarget" ||
          *method == "Target.detachedFromTarget" ||
          *method == "Target.targetDestroyed") {
        const base::DictValue* params = dict.FindDict("params");
        const std::string* child = params ? params->FindString("sessionId")
                                          : nullptr;
        if (child && *method == "Target.attachedToTarget") {
          NoteChildSession(*child, root_session);
          // Keep the announced targetInfo so Target.getTargets can list the
          // OOPIF as type=iframe with its url, which is how the SDK finds it.
          if (const base::DictValue* info = params->FindDict("targetInfo")) {
            if (const std::string* target_id = info->FindString("targetId")) {
              child_target_infos_[*target_id] = info->Clone();
              child_session_targets_[*child] = *target_id;
            }
          }
        } else if (child) {
          ForgetChildSession(*child);
        } else if (const std::string* target_id =
                       params ? params->FindString("targetId") : nullptr) {
          child_target_infos_.erase(*target_id);
          std::erase_if(child_session_targets_, [&](const auto& entry) {
            return entry.second == *target_id;
          });
        }
      }
      if (IsAutomationSuppressed(session_id) &&
          *method == "Runtime.consoleAPICalled") {
        return;
      }
      if (*method == "Page.javascriptDialogOpening" ||
          *method == "Page.javascriptDialogClosed") {
        if (!dict.FindString("sessionId") && !session_id.empty()) {
          dict.Set("sessionId", session_id);
        }
        std::string wrapped;
        if (base::JSONWriter::Write(base::Value(dict.Clone()), &wrapped)) {
          NoteDialogEvent(session_id, *method, wrapped);
          Deliver(wrapped, session_id, root_session);
          return;
        }
      }
    }
    if (IsAutomationSuppressed(session_id)) {
      base::Value stripped(dict.Clone());
      StripStackTraces(stripped);
      if (!stripped.GetDict().FindString("sessionId") && !session_id.empty()) {
        stripped.GetDict().Set("sessionId", session_id);
      }
      std::string wrapped;
      if (base::JSONWriter::Write(stripped, &wrapped)) {
        Deliver(wrapped, session_id, root_session);
        return;
      }
    }
    // Child flat sessions already carry sessionId from content.
    if (!dict.FindString("sessionId") && !root_session.empty()) {
      dict.Set("sessionId", root_session);
      std::string wrapped;
      if (base::JSONWriter::Write(base::Value(dict.Clone()), &wrapped)) {
        Deliver(wrapped, session_id, root_session);
        return;
      }
    }
  }
  // Not a JSON object: it can only be attributed to the host's root session.
  Deliver(json, root_session, root_session);
}

void SpaceDevToolsClient::AgentHostClosed(
    content::DevToolsAgentHost* agent_host) {
  const std::string session_id = SessionIdForHost(agent_host);
  if (!session_id.empty()) {
    sessions_.erase(session_id);
    session_owners_.erase(session_id);
    ForgetChildSessions(session_id);
    std::erase_if(open_dialogs_, [&](const OpenDialog& dialog) {
      return dialog.session_id == session_id;
    });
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
