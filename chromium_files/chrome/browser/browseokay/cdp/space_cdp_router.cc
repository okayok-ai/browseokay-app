// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/cdp/space_cdp_router.h"

#include <cmath>
#include <utility>

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/download/space_download.h"
#include "chrome/browser/browseokay/cdp/space_devtools_client.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/ui/space_overlay_view.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/version_info/version_info.h"
#include "components/version_info/version_info_with_user_agent.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"
#include "v8/include/v8-version-string.h"

namespace browseokay {
namespace {

constexpr int kCdpInvalidParams = -32602;
constexpr int kCdpInternalError = -32603;
constexpr int kCdpMethodNotFound = -32601;

content::WebContents* FindWebContentsByTargetId(Space& space,
                                                const std::string& target_id) {
  BrowserWindowInterface* browser = space.browser();
  if (!browser) {
    return nullptr;
  }
  TabStripModel* model = browser->GetTabStripModel();
  if (!model) {
    return nullptr;
  }
  for (int i = 0; i < model->count(); ++i) {
    content::WebContents* contents = model->GetWebContentsAt(i);
    if (!contents) {
      continue;
    }
    scoped_refptr<content::DevToolsAgentHost> host =
        content::DevToolsAgentHost::GetOrCreateFor(contents);
    if (host && host->GetId() == target_id) {
      return contents;
    }
  }
  return nullptr;
}

void PushJsonToSinks(Space& space,
                     SpaceDevToolsClient::Sink* requester,
                     const std::string& json) {
  // Router-generated responses belong to the connection that asked.
  space.devtools_client().PushCdpJsonToSink(requester, json);
}

std::optional<double> ReadFiniteDouble(const base::DictValue* dict,
                                       const char* key) {
  if (!dict) {
    return std::nullopt;
  }
  std::optional<double> v;
  if (const auto d = dict->FindDouble(key)) {
    v = d;
  } else if (const auto i = dict->FindInt(key)) {
    v = static_cast<double>(*i);
  }
  if (v.has_value() && std::isfinite(*v)) {
    return v;
  }
  return std::nullopt;
}

void MaybeNotifyOverlayForCdpInput(Space& space,
                                   const std::string& method,
                                   const base::DictValue& dict) {
  if (space.ownership() != "agent" || space.user_in_control() ||
      space.task_status() != TaskStatus::kRunning) {
    return;
  }
  SpaceOverlayView* overlay = space.overlay();
  if (!overlay) {
    return;
  }
  const base::DictValue* params = dict.FindDict("params");
  if (method == "Input.dispatchMouseEvent") {
    const std::string* type = params ? params->FindString("type") : nullptr;
    const std::optional<double> x = ReadFiniteDouble(params, "x");
    const std::optional<double> y = ReadFiniteDouble(params, "y");
    if (!type || !x.has_value() || !y.has_value()) {
      return;
    }
    if (*type == "mousePressed") {
      overlay->ShowAgentGesture("press", "正在点击", *x, *y);
    } else if (*type == "mouseMoved") {
      overlay->ShowAgentGesture("move", "正在浏览网页", *x, *y);
    } else if (*type == "mouseWheel") {
      overlay->ShowAgentGesture("scroll", "正在滚动页面", *x, *y);
    }
    return;
  }
  if (method == "Input.insertText") {
    overlay->ShowAgentGesture("write", "正在输入内容", std::nullopt,
                              std::nullopt);
    return;
  }
  if (method == "Input.dispatchKeyEvent") {
    const std::string* type = params ? params->FindString("type") : nullptr;
    if (type &&
        (*type == "keyDown" || *type == "rawKeyDown" || *type == "char")) {
      const std::string* text = params->FindString("text");
      if (text && !text->empty()) {
        overlay->ShowAgentGesture("write", "正在输入内容", std::nullopt,
                                  std::nullopt);
      } else {
        overlay->ShowAgentGesture("key", "正在按键", std::nullopt,
                                  std::nullopt);
      }
    }
    return;
  }
  if (method == "Page.navigate") {
    overlay->ShowAgentGesture("browse", "正在打开网页", std::nullopt,
                              std::nullopt);
  }
}

}  // namespace

base::DictValue MakeTargetInfo(content::DevToolsAgentHost* host) {
  base::DictValue info;
  if (!host) {
    return info;
  }
  info.Set("targetId", host->GetId());
  // Prefer "page" for web contents (ego/SDK expect page targets).
  std::string type = host->GetType();
  if (type == content::DevToolsAgentHost::kTypeTab) {
    type = content::DevToolsAgentHost::kTypePage;
  }
  info.Set("type", type);
  info.Set("title", host->GetTitle());
  info.Set("url", host->GetURL().spec());
  info.Set("attached", host->IsAttached());
  info.Set("canAccessOpener", host->CanAccessOpener());
  const std::string opener = host->GetOpenerId();
  if (!opener.empty()) {
    info.Set("openerId", opener);
  }
  return info;
}

std::string MakeCdpSuccess(int id,
                           base::DictValue result,
                           const std::optional<std::string>& session_id) {
  base::DictValue msg;
  msg.Set("id", id);
  msg.Set("result", std::move(result));
  if (session_id.has_value()) {
    msg.Set("sessionId", *session_id);
  }
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(msg)), &out);
  return out;
}

std::string MakeCdpError(int id,
                         int code,
                         const std::string& message,
                         const std::optional<std::string>& session_id) {
  base::DictValue err;
  err.Set("code", code);
  err.Set("message", message);
  base::DictValue msg;
  msg.Set("id", id);
  msg.Set("error", std::move(err));
  if (session_id.has_value()) {
    msg.Set("sessionId", *session_id);
  }
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(msg)), &out);
  return out;
}

SpaceCdpResult HandleSpaceCdpMessage(
    Space& space,
    const std::string& cdp_json,
    SpaceDevToolsClient::Sink* requester) {
  SpaceCdpResult result;

  auto parsed = base::JSONReader::ReadAndReturnValueWithError(
      cdp_json, base::JSON_PARSE_RFC);
  if (!parsed.has_value() || !parsed->is_dict()) {
    result.error_message = "Invalid CDP JSON";
    result.error_code = ego_errors::kCdpSendFailed;
    return result;
  }

  base::DictValue& dict = parsed->GetDict();
  const std::string* method = dict.FindString("method");
  const std::optional<int> id = dict.FindInt("id");
  const std::string* session_id_ptr = dict.FindString("sessionId");
  std::optional<std::string> session_id =
      session_id_ptr ? std::optional<std::string>(*session_id_ptr)
                     : std::nullopt;

  // Page.setDownloadBehavior is session-scoped in CDP but profile-wide in
  // content. Keep it on the Space so Spaces do not clobber each other.
  if (method && *method == "Page.setDownloadBehavior") {
    ApplySpaceDownloadBehavior(space, dict);
    if (id.has_value()) {
      PushJsonToSinks(space, requester,
                      MakeCdpSuccess(*id, base::DictValue(), session_id));
    }
    result.ok = true;
    return result;
  }

  // egoAutomated is a page-session command. Handle it before content so
  // unknown domains are not reported as browser-level misses.
  if (method && method->starts_with("egoAutomated.") &&
      session_id.has_value()) {
    if (*method == "egoAutomated.enable") {
      space.devtools_client().SetAutomationSuppressed(*session_id, true);
    } else if (*method == "egoAutomated.disable") {
      space.devtools_client().SetAutomationSuppressed(*session_id, false);
    }
    if (id.has_value()) {
      PushJsonToSinks(space, requester,
                      MakeCdpSuccess(*id, base::DictValue(), session_id));
    }
    result.ok = true;
    return result;
  }

  // Session-scoped messages: our own root sessions and content-allocated
  // child sessions (OOPIF / flatten, see Target.attachedToTarget) both go to
  // the host of their session. The child path is required: SDK auto-attach
  // uses waitForDebuggerOnStart:true, so the paused OOPIF only resumes when
  // its child session receives Runtime.runIfWaitingForDebugger.
  if (session_id.has_value()) {
    if (space.devtools_client().HasSession(*session_id)) {
      if (!space.devtools_client().IsSessionOwnedBy(*session_id, requester)) {
        result.error_message = "No session with given id found";
        result.error_code = ego_errors::kCdpSendFailed;
        return result;
      }
      if (method) {
        MaybeNotifyOverlayForCdpInput(space, *method, dict);
      }
      space.devtools_client().DispatchToSession(*session_id, cdp_json);
      result.ok = true;
      return result;
    }
    if (method) {
      MaybeNotifyOverlayForCdpInput(space, *method, dict);
    }
    if (space.devtools_client().DispatchToChildSession(*session_id, cdp_json,
                                                       requester)) {
      result.ok = true;
      return result;
    }
    // Unknown session id (neither ours nor a known child): reject instead of
    // falling through to the browser-level mini Target domain, which would
    // answer a session command with the wrong domain's result.
    result.error_message = "No session with given id found";
    result.error_code = ego_errors::kCdpSendFailed;
    return result;
  }

  // Browser-level mini Target / Browser domain (no sessionId, or unknown).
  if (!method) {
    result.error_message = "CDP method missing";
    result.error_code = ego_errors::kCdpSendFailed;
    return result;
  }

  auto reply_ok = [&](base::DictValue body) {
    if (id.has_value()) {
      PushJsonToSinks(space, requester,
                      MakeCdpSuccess(*id, std::move(body), session_id));
    }
    result.ok = true;
  };
  auto reply_err = [&](int code, const std::string& message) {
    if (id.has_value()) {
      PushJsonToSinks(space, requester,
                      MakeCdpError(*id, code, message, session_id));
      result.ok = true;  // protocol-level error already delivered
    } else {
      result.error_message = message;
      result.error_code = ego_errors::kCdpSendFailed;
    }
  };

  if (*method == "Browser.getVersion") {
    base::DictValue body;
    body.Set("protocolVersion",
             std::string(content::DevToolsAgentHost::GetProtocolVersion()));
    body.Set("product",
             version_info::GetProductNameAndVersionForUserAgent());
    body.Set("revision", "0");
    body.Set("userAgent",
             version_info::GetProductNameAndVersionForUserAgent());
    body.Set("jsVersion", std::string(V8_VERSION_STRING));
    reply_ok(std::move(body));
    return result;
  }

  if (*method == "Browser.setDownloadBehavior") {
    ApplySpaceDownloadBehavior(space, dict);
    reply_ok(base::DictValue());
    return result;
  }

  if (*method == "Browser.cancelDownload") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* guid = params ? params->FindString("guid") : nullptr;
    if (!guid || !CancelSpaceDownload(space, *guid)) {
      reply_err(kCdpInternalError, "Download not found");
      return result;
    }
    reply_ok(base::DictValue());
    return result;
  }

  if (*method == "Target.getTargets" || *method == "Target.setDiscoverTargets") {
    base::ListValue target_infos;
    BrowserWindowInterface* browser = space.browser();
    TabStripModel* model = browser ? browser->GetTabStripModel() : nullptr;
    if (model) {
      for (int i = 0; i < model->count(); ++i) {
        content::WebContents* contents = model->GetWebContentsAt(i);
        if (!contents) {
          continue;
        }
        scoped_refptr<content::DevToolsAgentHost> host =
            content::DevToolsAgentHost::GetOrCreateFor(contents);
        target_infos.Append(MakeTargetInfo(host.get()));
      }
    }
    space.devtools_client().AppendChildTargetInfos(&target_infos);
    if (*method == "Target.setDiscoverTargets") {
      const base::DictValue* params = dict.FindDict("params");
      const bool discover =
          params ? params->FindBool("discover").value_or(true) : true;
      space.SetDiscoverTargets(discover);
      reply_ok(base::DictValue());
      return result;
    }
    base::DictValue body;
    body.Set("targetInfos", std::move(target_infos));
    reply_ok(std::move(body));
    return result;
  }

  if (*method == "Target.getTargetInfo") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* target_id =
        params ? params->FindString("targetId") : nullptr;
    if (!target_id) {
      reply_err(kCdpInvalidParams, "targetId required");
      return result;
    }
    content::WebContents* contents =
        FindWebContentsByTargetId(space, *target_id);
    if (!contents) {
      // OOPIF iframe target announced by Target.attachedToTarget.
      std::optional<base::DictValue> child_info =
          space.devtools_client().ChildTargetInfo(*target_id);
      if (!child_info.has_value()) {
        reply_err(kCdpInternalError, "No target with given id found");
        return result;
      }
      base::DictValue body;
      body.Set("targetInfo", std::move(*child_info));
      reply_ok(std::move(body));
      return result;
    }
    scoped_refptr<content::DevToolsAgentHost> host =
        content::DevToolsAgentHost::GetOrCreateFor(contents);
    base::DictValue body;
    body.Set("targetInfo", MakeTargetInfo(host.get()));
    reply_ok(std::move(body));
    return result;
  }

  if (*method == "Target.attachToTarget") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* target_id =
        params ? params->FindString("targetId") : nullptr;
    if (!target_id) {
      reply_err(kCdpInvalidParams, "targetId required");
      return result;
    }
    content::WebContents* contents =
        FindWebContentsByTargetId(space, *target_id);
    if (!contents) {
      // Already flat-attached by content auto-attach: hand the SDK the existing
      // child session id instead of opening a second client session (content
      // allows one DevToolsSession per client per host).
      std::optional<std::string> child_session =
          space.devtools_client().ChildSessionForTarget(*target_id, requester);
      if (!child_session.has_value()) {
        reply_err(kCdpInternalError, "No target with given id found");
        return result;
      }
      base::DictValue body;
      body.Set("sessionId", std::move(*child_session));
      reply_ok(std::move(body));
      return result;
    }
    scoped_refptr<content::DevToolsAgentHost> host =
        content::DevToolsAgentHost::GetOrCreateFor(contents);
    const std::string new_session =
        space.devtools_client().AttachHost(std::move(host), requester);
    if (new_session.empty()) {
      reply_err(kCdpInternalError, "Failed to attach to target");
      return result;
    }
    base::DictValue body;
    body.Set("sessionId", new_session);
    reply_ok(std::move(body));
    return result;
  }

  if (*method == "Target.detachFromTarget") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* sid =
        params ? params->FindString("sessionId") : nullptr;
    if (!sid || !space.devtools_client().DetachSession(*sid, requester)) {
      reply_err(kCdpInternalError, "Session not found");
      return result;
    }
    reply_ok(base::DictValue());
    return result;
  }

  if (*method == "Target.activateTarget") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* target_id =
        params ? params->FindString("targetId") : nullptr;
    if (!target_id) {
      reply_err(kCdpInvalidParams, "targetId required");
      return result;
    }
    content::WebContents* contents =
        FindWebContentsByTargetId(space, *target_id);
    if (!contents) {
      reply_err(kCdpInternalError, "No target with given id found");
      return result;
    }
    const bool window_visible = space.browser() &&
                                space.browser()->GetWindow() &&
                                space.browser()->GetWindow()->IsVisible();
    if (!window_visible) {
      if (space.browser()) {
        if (TabStripModel* model = space.browser()->GetTabStripModel()) {
          const int idx = model->GetIndexOfWebContents(contents);
          if (idx != TabStripModel::kNoTab) {
            model->ActivateTabAt(idx);
          }
        }
      }
      space.UpdateAgentKeepAlive();
    } else {
      scoped_refptr<content::DevToolsAgentHost> host =
          content::DevToolsAgentHost::GetOrCreateFor(contents);
      if (host) {
        host->Activate();
      }
    }
    reply_ok(base::DictValue());
    return result;
  }

  if (*method == "Target.closeTarget") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* target_id =
        params ? params->FindString("targetId") : nullptr;
    if (!target_id) {
      reply_err(kCdpInvalidParams, "targetId required");
      return result;
    }
    content::WebContents* contents =
        FindWebContentsByTargetId(space, *target_id);
    bool success = false;
    if (contents) {
      scoped_refptr<content::DevToolsAgentHost> host =
          content::DevToolsAgentHost::GetOrCreateFor(contents);
      success = host && host->Close();
    }
    base::DictValue body;
    body.Set("success", success);
    reply_ok(std::move(body));
    return result;
  }

  if (*method == "Target.createTarget") {
    const base::DictValue* params = dict.FindDict("params");
    const std::string* url = params ? params->FindString("url") : nullptr;
    if (!url || !space.browser()) {
      reply_err(kCdpInvalidParams, "url required");
      return result;
    }
    NavigateParams nav(space.browser(), GURL(*url), ui::PAGE_TRANSITION_TYPED);
    nav.disposition = WindowOpenDisposition::kNewForegroundTab;
    const bool window_visible = space.browser()->GetWindow() &&
                                space.browser()->GetWindow()->IsVisible();
    if (!window_visible) {
      nav.window_action = NavigateParams::WindowAction::kNoAction;
    }
    Navigate(&nav);
    space.UpdateAgentKeepAlive();
    content::WebContents* contents = nav.navigated_or_inserted_contents;
    std::string new_id;
    if (contents) {
      scoped_refptr<content::DevToolsAgentHost> host =
          content::DevToolsAgentHost::GetOrCreateFor(contents);
      if (host) {
        new_id = host->GetId();
      }
    }
    base::DictValue body;
    body.Set("targetId", new_id);
    reply_ok(std::move(body));
    return result;
  }

  if (*method == "Target.setAutoAttach") {
    // design §5.3: child sessions from a page-session Target.setAutoAttach
    // belong to content. Those messages carry a sessionId and are forwarded
    // above. Browser-level setAutoAttach has no child session to attach here.
    reply_ok(base::DictValue());
    return result;
  }

  // Unknown browser-level method — no compatibility layer (design §5.3).
  reply_err(kCdpMethodNotFound, "'" + *method + "' wasn't found");
  return result;
}

}  // namespace browseokay
