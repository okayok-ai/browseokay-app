// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_BROWSER_EVENT_HUB_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_BROWSER_EVENT_HUB_H_

#include <map>
#include <memory>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"

class BrowserWindowInterface;
class TabStripModel;

namespace content {
class WebContents;
}

namespace browseokay {

// UI-thread hub that coalesces active Space / TabStrip / WebContents changes
// into `browser.contextChanged` snapshots only while subscribers are active.
class BrowserEventHub : public TabStripModelObserver {
 public:
  using EventCallback = base::RepeatingCallback<void(const std::string& reason,
                                                     const base::DictValue& context)>;

  static BrowserEventHub* GetInstance();

  BrowserEventHub(const BrowserEventHub&) = delete;
  BrowserEventHub& operator=(const BrowserEventHub&) = delete;

  base::CallbackListSubscription Subscribe(EventCallback callback);

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;

 private:
  friend class base::NoDestructor<BrowserEventHub>;
  class TabObserver;

  BrowserEventHub();
  ~BrowserEventHub() override;

  void OnSubscriberRemoved();
  void StartObserving();
  void StopObserving();
  void RefreshObservedBrowser();
  void AttachObservedBrowser(BrowserWindowInterface* browser);
  void DetachObservedBrowser();
  void SyncTabObservers();
  void WatchTab(content::WebContents* contents);
  void UnwatchTab(content::WebContents* contents);
  void OnSpacesChanged();
  void OnObservedBrowserClosed(BrowserWindowInterface* closed);
  void ScheduleEmit(const std::string& reason, int priority);
  void FlushEmit();

  bool observing_ = false;
  base::RepeatingCallbackList<void(const std::string&, const base::DictValue&)>
      subscribers_;
  base::CallbackListSubscription spaces_changed_subscription_;
  raw_ptr<BrowserWindowInterface> observed_browser_ = nullptr;
  raw_ptr<TabStripModel> observed_model_ = nullptr;
  base::CallbackListSubscription browser_closed_subscription_;
  std::map<content::WebContents*, std::unique_ptr<TabObserver>> tab_observers_;
  base::OneShotTimer emit_timer_;
  std::string pending_reason_;
  int pending_priority_ = 0;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_BROWSER_EVENT_HUB_H_
