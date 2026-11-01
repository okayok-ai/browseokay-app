// Copyright 2026 Okayok AI
// Phase 1: DevToolsAgentHostClient owned by Space (design §5.3).
// Survives AgentConnection disconnect so dialogs are not torn down.

#ifndef CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_DEVTOOLS_CLIENT_H_
#define CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_DEVTOOLS_CLIENT_H_

#include <map>
#include <set>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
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
  void UnbindSink(Sink* sink);

  // Attach |host| (flatten-style). Returns sessionId or empty on failure.
  std::string AttachHost(scoped_refptr<content::DevToolsAgentHost> host);
  bool DetachSession(const std::string& session_id);
  bool HasSession(const std::string& session_id) const;
  content::DevToolsAgentHost* HostForSession(const std::string& session_id);

  // Forward a CDP message that already targets a page/child session.
  // |session_id| is our root mapping; child sessionIds inside JSON are kept.
  void DispatchToSession(const std::string& session_id,
                         const std::string& json_message);

  // Open Page.javascriptDialog* events, replayed after the next Page.enable.
  void ReplayOpenDialogs(const std::string& session_id);

  // Detach all hosts (Space closing). Does not require sinks.
  void ForceDetachAll();

  // Push a CDP JSON string to all bound AgentConnection sinks.
  void PushCdpJson(const std::string& json);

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
  void NoteDialogEvent(const std::string& session_id,
                       const std::string& method,
                       const std::string& json);
  std::string AllocateSessionId();
  std::string SessionIdForHost(content::DevToolsAgentHost* host) const;

  int next_session_seq_ = 1;
  std::map<std::string, scoped_refptr<content::DevToolsAgentHost>> sessions_;
  std::vector<OpenDialog> open_dialogs_;
  std::set<raw_ptr<Sink>> sinks_;
  base::WeakPtrFactory<SpaceDevToolsClient> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_DEVTOOLS_CLIENT_H_
