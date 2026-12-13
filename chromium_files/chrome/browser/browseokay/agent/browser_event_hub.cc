// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/browser_event_hub.h"

#include <optional>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"

namespace browseokay {

namespace {
constexpr base::TimeDelta kCoalesceDelay = base::Milliseconds(40);
}  // namespace

class BrowserEventHub::TabObserver : public content::WebContentsObserver {
 public:
  TabObserver(BrowserEventHub* hub, content::WebContents* contents)
      : content::WebContentsObserver(contents), hub_(hub) {}
  TabObserver(const TabObserver&) = delete;
  TabObserver& operator=(const TabObserver&) = delete;
  ~TabObserver() override = default;

  void DidFinishNavigation(content::NavigationHandle* handle) override {
    if (handle && handle->IsInPrimaryMainFrame() && handle->HasCommitted()) {
      hub_->ScheduleEmit("tab_updated", /*priority=*/2);
    }
  }

  void TitleWasSet(content::NavigationEntry* /*entry*/) override {
    hub_->ScheduleEmit("tab_updated", /*priority=*/1);
  }

  void WebContentsDestroyed() override {
    content::WebContents* wc = web_contents();
    BrowserEventHub* hub = hub_.get();
    hub_ = nullptr;
    if (hub && wc) {
      // Deletes |this|; do not touch members afterwards.
      hub->UnwatchTab(wc);
    }
  }

 private:
  raw_ptr<BrowserEventHub> hub_;
};

// static
BrowserEventHub* BrowserEventHub::GetInstance() {
  static base::NoDestructor<BrowserEventHub> instance;
  return instance.get();
}

BrowserEventHub::BrowserEventHub() {
  subscribers_.set_removal_callback(base::BindRepeating(
      &BrowserEventHub::OnSubscriberRemoved, base::Unretained(this)));
}

BrowserEventHub::~BrowserEventHub() {
  StopObserving();
}

base::CallbackListSubscription BrowserEventHub::Subscribe(
    EventCallback callback) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  base::CallbackListSubscription sub = subscribers_.Add(std::move(callback));
  if (!observing_) {
    StartObserving();
  }
  return sub;
}

void BrowserEventHub::OnSubscriberRemoved() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (subscribers_.empty() && observing_) {
    StopObserving();
  }
}

void BrowserEventHub::StartObserving() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (observing_) {
    return;
  }
  observing_ = true;
  spaces_changed_subscription_ =
      SpaceService::GetInstance()->RegisterSpacesChangedCallback(
          base::BindRepeating(&BrowserEventHub::OnSpacesChanged,
                              base::Unretained(this)));
  RefreshObservedBrowser();
}

void BrowserEventHub::StopObserving() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  observing_ = false;
  emit_timer_.Stop();
  pending_reason_.clear();
  pending_priority_ = 0;
  spaces_changed_subscription_ = {};
  DetachObservedBrowser();
}

void BrowserEventHub::RefreshObservedBrowser() {
  if (!observing_) {
    return;
  }
  Space* active = SpaceService::GetInstance()->GetActiveContextSpace(std::nullopt);
  AttachObservedBrowser(active ? active->browser() : nullptr);
}

void BrowserEventHub::AttachObservedBrowser(BrowserWindowInterface* browser) {
  TabStripModel* model = browser ? browser->GetTabStripModel() : nullptr;
  if (browser == observed_browser_ && model == observed_model_) {
    SyncTabObservers();
    return;
  }
  DetachObservedBrowser();
  if (!browser || !model) {
    return;
  }
  observed_browser_ = browser;
  observed_model_ = model;
  browser_closed_subscription_ = browser->RegisterBrowserDidClose(
      base::BindRepeating(&BrowserEventHub::OnObservedBrowserClosed,
                          base::Unretained(this)));
  observed_model_->AddObserver(this);
  SyncTabObservers();
}

void BrowserEventHub::SyncTabObservers() {
  if (!observed_model_) {
    tab_observers_.clear();
    return;
  }
  std::set<content::WebContents*> current;
  for (int i = 0; i < observed_model_->count(); ++i) {
    if (content::WebContents* wc = observed_model_->GetWebContentsAt(i)) {
      current.insert(wc);
    }
  }
  for (auto it = tab_observers_.begin(); it != tab_observers_.end();) {
    if (!current.contains(it->first)) {
      it = tab_observers_.erase(it);
    } else {
      ++it;
    }
  }
  for (content::WebContents* wc : current) {
    WatchTab(wc);
  }
}

void BrowserEventHub::DetachObservedBrowser() {
  tab_observers_.clear();
  browser_closed_subscription_ = {};
  if (observed_model_) {
    observed_model_->RemoveObserver(this);
    observed_model_ = nullptr;
  }
  observed_browser_ = nullptr;
}

void BrowserEventHub::WatchTab(content::WebContents* contents) {
  if (!contents || tab_observers_.contains(contents)) {
    return;
  }
  tab_observers_.emplace(contents, std::make_unique<TabObserver>(this, contents));
}

void BrowserEventHub::UnwatchTab(content::WebContents* contents) {
  if (!contents) {
    return;
  }
  tab_observers_.erase(contents);
}

void BrowserEventHub::OnSpacesChanged() {
  if (!observing_ || SpaceService::GetInstance()->is_swapping_stage()) {
    return;
  }
  RefreshObservedBrowser();
  ScheduleEmit("space_changed", /*priority=*/4);
}

void BrowserEventHub::OnObservedBrowserClosed(BrowserWindowInterface* closed) {
  if (closed != observed_browser_) {
    return;
  }
  DetachObservedBrowser();
  if (observing_) {
    RefreshObservedBrowser();
    ScheduleEmit("space_changed", /*priority=*/4);
  }
}

void BrowserEventHub::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (!observing_ || tab_strip_model != observed_model_ ||
      SpaceService::GetInstance()->is_swapping_stage()) {
    return;
  }
  switch (change.type()) {
    case TabStripModelChange::kInserted:
      for (const auto& added : change.GetInsert()->contents) {
        WatchTab(added.contents);
      }
      ScheduleEmit("tab_created", /*priority=*/3);
      break;
    case TabStripModelChange::kRemoved:
      for (const auto& gone : change.GetRemove()->contents) {
        UnwatchTab(gone.contents);
      }
      ScheduleEmit("tab_closed", /*priority=*/3);
      break;
    case TabStripModelChange::kReplaced: {
      const TabStripModelChange::Replace* replace = change.GetReplace();
      UnwatchTab(replace->old_contents);
      WatchTab(replace->new_contents);
      ScheduleEmit("tab_updated", /*priority=*/2);
      break;
    }
    case TabStripModelChange::kMoved:
      ScheduleEmit("tab_updated", /*priority=*/1);
      break;
    case TabStripModelChange::kSelectionOnly:
      break;
  }
  if (selection.active_tab_changed()) {
    ScheduleEmit("tab_activated", /*priority=*/3);
  }
}

void BrowserEventHub::ScheduleEmit(const std::string& reason, int priority) {
  if (!observing_) {
    return;
  }
  if (pending_reason_.empty() || priority > pending_priority_) {
    pending_reason_ = reason;
    pending_priority_ = priority;
  }
  if (!emit_timer_.IsRunning()) {
    emit_timer_.Start(FROM_HERE, kCoalesceDelay,
                      base::BindOnce(&BrowserEventHub::FlushEmit,
                                     base::Unretained(this)));
  }
}

void BrowserEventHub::FlushEmit() {
  if (!observing_ || subscribers_.empty()) {
    pending_reason_.clear();
    pending_priority_ = 0;
    return;
  }
  std::string reason =
      pending_reason_.empty() ? "tab_updated" : std::move(pending_reason_);
  pending_reason_.clear();
  pending_priority_ = 0;
  RefreshObservedBrowser();
  base::Value ctx = SpaceService::GetInstance()->GetActiveBrowserContext(
      std::nullopt, base::DictValue());
  if (ctx.is_dict()) {
    subscribers_.Notify(reason, ctx.GetDict());
  }
}

}  // namespace browseokay
