// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/cdp/space_target_discovery.h"

#include "base/json/json_writer.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/browseokay/cdp/space_cdp_router.h"
#include "chrome/browser/browseokay/cdp/space_devtools_client.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/web_contents.h"

namespace browseokay {

SpaceTargetDiscovery::SpaceTargetDiscovery(Space* space) : space_(space) {}

SpaceTargetDiscovery::~SpaceTargetDiscovery() {
  Detach();
}

void SpaceTargetDiscovery::SetEnabled(bool enabled) {
  enabled_ = enabled;
  if (enabled_) {
    ids_.clear();
    Rebind();
  } else {
    Detach();
  }
}

void SpaceTargetDiscovery::Detach() {
  if (model_) {
    model_->RemoveObserver(this);
    model_ = nullptr;
  }
}

void SpaceTargetDiscovery::Rebind() {
  Detach();
  if (!enabled_ || !space_ || !space_->browser()) {
    return;
  }
  model_ = space_->browser()->GetTabStripModel();
  if (!model_) {
    return;
  }
  model_->AddObserver(this);
  for (int i = 0; i < model_->count(); ++i) {
    content::WebContents* wc = model_->GetWebContentsAt(i);
    if (!ids_.contains(wc)) {
      EmitCreated(wc);
    }
  }
}

void SpaceTargetDiscovery::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  (void)tab_strip_model;
  (void)selection;
  if (!enabled_) {
    return;
  }
  // Get*() is a std::get on the change variant; with -fno-exceptions the wrong
  // alternative aborts. Branch on type() before touching the payload.
  switch (change.type()) {
    case TabStripModelChange::kInserted:
      for (const auto& added : change.GetInsert()->contents) {
        EmitCreated(added.contents);
      }
      break;
    case TabStripModelChange::kRemoved:
      for (const auto& gone : change.GetRemove()->contents) {
        EmitDestroyed(gone.contents);
      }
      break;
    case TabStripModelChange::kReplaced: {
      const TabStripModelChange::Replace* replace = change.GetReplace();
      EmitDestroyed(replace->old_contents);
      EmitCreated(replace->new_contents);
      break;
    }
    case TabStripModelChange::kMoved:
    case TabStripModelChange::kSelectionOnly:
      break;
  }
}

void SpaceTargetDiscovery::OnTabChangedAt(tabs::TabInterface* tab,
                                         TabChangeType change_type) {
  if (!enabled_ || !tab) {
    return;
  }
  // Title and URL ride on kAll / kLoadingOnly. Skip attention-only noise.
  if (change_type != TabChangeType::kAll &&
      change_type != TabChangeType::kLoadingOnly) {
    return;
  }
  EmitInfoChanged(tab->GetContents());
}

std::string SpaceTargetDiscovery::TargetIdFor(content::WebContents* contents) {
  if (!contents) {
    return {};
  }
  auto it = ids_.find(contents);
  if (it != ids_.end()) {
    return it->second;
  }
  scoped_refptr<content::DevToolsAgentHost> host =
      content::DevToolsAgentHost::GetOrCreateFor(contents);
  if (!host) {
    return {};
  }
  ids_[contents] = host->GetId();
  return host->GetId();
}

void SpaceTargetDiscovery::Emit(const std::string& method,
                                base::DictValue params) {
  if (!space_) {
    return;
  }
  base::DictValue msg;
  msg.Set("method", method);
  msg.Set("params", std::move(params));
  std::string json;
  if (!base::JSONWriter::Write(base::Value(std::move(msg)), &json)) {
    return;
  }
  space_->devtools_client().PushCdpJson(json);
}

void SpaceTargetDiscovery::EmitCreated(content::WebContents* contents) {
  if (!contents) {
    return;
  }
  scoped_refptr<content::DevToolsAgentHost> host =
      content::DevToolsAgentHost::GetOrCreateFor(contents);
  if (!host) {
    return;
  }
  ids_[contents] = host->GetId();
  base::DictValue params;
  params.Set("targetInfo", MakeTargetInfo(host.get()));
  Emit("Target.targetCreated", std::move(params));
}

void SpaceTargetDiscovery::EmitDestroyed(content::WebContents* contents) {
  if (!contents) {
    return;
  }
  std::string id = TargetIdFor(contents);
  ids_.erase(contents);
  if (id.empty()) {
    return;
  }
  base::DictValue params;
  params.Set("targetId", id);
  Emit("Target.targetDestroyed", std::move(params));
}

void SpaceTargetDiscovery::EmitInfoChanged(content::WebContents* contents) {
  if (!contents) {
    return;
  }
  scoped_refptr<content::DevToolsAgentHost> host =
      content::DevToolsAgentHost::GetOrCreateFor(contents);
  if (!host) {
    return;
  }
  ids_[contents] = host->GetId();
  base::DictValue params;
  params.Set("targetInfo", MakeTargetInfo(host.get()));
  Emit("Target.targetInfoChanged", std::move(params));
}

}  // namespace browseokay
