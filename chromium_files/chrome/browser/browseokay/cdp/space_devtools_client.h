// Copyright 2026 Okayok AI
// Phase 1: DevToolsAgentHostClient owned by Space (design §5.3).
// Survives AgentConnection disconnect so dialogs are not torn down.

#ifndef CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_DEVTOOLS_CLIENT_H_
#define CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_DEVTOOLS_CLIENT_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"

namespace browseokay {

class SpaceDevToolsClient : public content::DevToolsAgentHostClient {
 public:
  // Sink receives raw CDP JSON strings to push on the AgentChannel (`{"cdp":...}`).
  class Sink {
   public:
    virtual ~Sink() = default;
    virtual void OnCdpMessage(const std::string& json) = 0;
  };

  SpaceDevToolsClient();
  ~SpaceDevToolsClient() override;

  SpaceDevToolsClient(const SpaceDevToolsClient&) = delete;
  SpaceDevToolsClient& operator=(const SpaceDevToolsClient&) = delete;

  void BindSink(Sink* sink);
  // Also drops this sink's session ownership. Sessions stay attached (dialogs
  // survive disconnect, design §5.3) and are adopted by the next connection
  // that attaches the same target.
  void UnbindSink(Sink* sink);

  // Attach |host| on behalf of |owner| (flatten-style). Returns sessionId or
  // empty on failure. A target already attached by another connection is
  // rejected so two helpers cannot race on one session id namespace.
  std::string AttachHost(scoped_refptr<content::DevToolsAgentHost> host,
                         Sink* owner);
  // Detach is only honored for the connection that owns the session (or for
  // an orphaned session whose owner disconnected).
  bool DetachSession(const std::string& session_id, Sink* requester);
  bool HasSession(const std::string& session_id) const;
  bool IsSessionOwnedBy(const std::string& session_id, Sink* sink) const;
  content::DevToolsAgentHost* HostForSession(const std::string& session_id);

  // Inbound (agent -> browser) message for a content-allocated child session
  // (OOPIF / flatten session created by Target.setAutoAttach). Those ids are
  // not in |sessions_|; route them to the host of their root session while
  // keeping the child sessionId inside the payload. Returns false when the id
  // is unknown or owned by a different connection.
  bool DispatchToChildSession(const std::string& session_id,
                              const std::string& json_message,
                              Sink* requester);

  // Child targets (OOPIF iframes) auto-attached under our root sessions, as
  // announced by Target.attachedToTarget. The mini Target domain merges these
  // into Target.getTargets so the SDK can discover frames.
  void AppendChildTargetInfos(base::ListValue* out) const;
  std::optional<base::DictValue> ChildTargetInfo(
      const std::string& target_id) const;
  // Content-assigned session id for an auto-attached child target, when the
  // requester owns its root session. Answers Target.attachToTarget for iframe
  // targets without opening a second client session.
  std::optional<std::string> ChildSessionForTarget(
      const std::string& target_id,
      Sink* requester) const;

  // Forward a CDP message that already targets a page/child session.
  // |session_id| is our root mapping; child sessionIds inside JSON are kept.
  void DispatchToSession(const std::string& session_id,
                         const std::string& json_message);

  // Open Page.javascriptDialog* events, replayed after the next Page.enable.
  void ReplayOpenDialogs(const std::string& session_id);

  // Detach all hosts (Space closing). Does not require sinks.
  void ForceDetachAll();

  // Push a CDP JSON string to all bound AgentConnection sinks. Browser-level
  // events (Target.targetCreated, ...) are Space-wide and stay broadcast.
  void PushCdpJson(const std::string& json);

  // Push a CDP JSON string to one connection (responses to its own request).
  void PushCdpJsonToSink(Sink* sink, const std::string& json);

  // egoAutomated.enable hides console events and stack traces for this session.
  void SetAutomationSuppressed(const std::string& session_id, bool suppressed);
  bool IsAutomationSuppressed(const std::string& session_id) const;

  // content::DevToolsAgentHostClient:
  void DispatchProtocolMessage(content::DevToolsAgentHost* agent_host,
                               base::span<const uint8_t> message) override;
  void AgentHostClosed(content::DevToolsAgentHost* agent_host) override;
  bool MayAttachToURL(const GURL& url, bool is_webui) override;
  bool IsTrusted() override;
  bool MayReadLocalFiles() override;
  bool MayWriteLocalFiles() override;
  bool AllowUnsafeOperations() override;
  std::string GetTypeForMetrics() override;

 private:
  struct OpenDialog {
    std::string session_id;
    std::string json;
  };

  void FanOut(const std::string& json);
  // Routes a host message to the connection that owns |session_id|. With no
  // owner (a connection unbound; the session kept for dialog replay) the
  // message is dropped rather than broadcast, which is what stops same-id
  // response mixups between connections (kernel fix K2).
  void Deliver(const std::string& json,
               const std::string& session_id,
               const std::string& root_session_id);
  Sink* OwnerForSession(const std::string& session_id) const;
  // |child_session_id| is allocated by content for a flat/OOPIF session; the
  // SDK learns it from Target.attachedToTarget before sending commands to it.
  void NoteChildSession(const std::string& child_session_id,
                        const std::string& root_session_id);
  void ForgetChildSession(const std::string& child_session_id);
  void ForgetChildSessions(const std::string& root_session_id);
  void NoteDialogEvent(const std::string& session_id,
                       const std::string& method,
                       const std::string& json);
  std::string AllocateSessionId();
  std::string SessionIdForHost(content::DevToolsAgentHost* host) const;

  int next_session_seq_ = 1;
  std::map<std::string, scoped_refptr<content::DevToolsAgentHost>> sessions_;
  std::set<std::string> automation_suppressed_;
  std::vector<OpenDialog> open_dialogs_;
  std::set<raw_ptr<Sink>> sinks_;
  // sessionId -> connection that issued Target.attachToTarget. Cleared on
  // detach, host close, and sink unbind (ownership becomes orphaned).
  std::map<std::string, raw_ptr<Sink>> session_owners_;
  // content-allocated child sessionId -> our root sessionId. Needed for
  // inbound routing: with waitForDebuggerOnStart:true the OOPIF renderer stays
  // paused until the SDK sends Runtime.runIfWaitingForDebugger to the child id.
  std::map<std::string, std::string> child_session_to_root_;
  // OOPIF iframe target info reported by Target.attachedToTarget and the
  // reverse session lookup needed to answer Target.getTargets/attachToTarget.
  std::map<std::string, base::DictValue> child_target_infos_;
  std::map<std::string, std::string> child_session_targets_;
  base::WeakPtrFactory<SpaceDevToolsClient> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_DEVTOOLS_CLIENT_H_
