// Copyright 2026 Okayok AI
// Target.setDiscoverTargets events for one Space window.

#ifndef CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_TARGET_DISCOVERY_H_
#define CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_TARGET_DISCOVERY_H_

#include <map>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/values.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"

class TabStripModel;

namespace content {
class WebContents;
}

namespace browseokay {

class Space;

// While discover is on, push Target.targetCreated, Target.targetDestroyed,
// and Target.targetInfoChanged for page targets in this Space.
class SpaceTargetDiscovery : public TabStripModelObserver {
 public:
  explicit SpaceTargetDiscovery(Space* space);
  ~SpaceTargetDiscovery() override;

  SpaceTargetDiscovery(const SpaceTargetDiscovery&) = delete;
  SpaceTargetDiscovery& operator=(const SpaceTargetDiscovery&) = delete;

  void SetEnabled(bool enabled);
  // Drop the tab-strip observation. Keeps the enabled bit so a reopened
  // window can Rebind().
  void Detach();
  void Rebind();

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabChangedAt(tabs::TabInterface* tab, TabChangeType change_type) override;

 private:
  void EmitCreated(content::WebContents* contents);
  void EmitDestroyed(content::WebContents* contents);
  void EmitInfoChanged(content::WebContents* contents);
  std::string TargetIdFor(content::WebContents* contents);
  void Emit(const std::string& method, base::DictValue params);

  raw_ptr<Space> space_;
  raw_ptr<TabStripModel> model_ = nullptr;
  bool enabled_ = false;
  std::map<content::WebContents*, std::string> ids_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_CDP_SPACE_TARGET_DISCOVERY_H_
