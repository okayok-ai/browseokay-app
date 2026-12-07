// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_SERVICE_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/timer/timer.h"
#include "base/values.h"

class Profile;

namespace history {
class QueryResults;
}

namespace network {
class SimpleURLLoader;
}

namespace browseokay {

struct SyncCounts {
  int bookmarks = 0;
  int history = 0;
  int tabs = 0;
  int reading_list = 0;
  int settings = 0;
  int extensions = 0;
};

struct SyncState {
  bool syncing = false;
  std::string profile_id;
  std::string last_synced_at;
  std::string last_error;
  bool bookmarks_enabled = true;
  bool history_enabled = true;
  bool reading_list_enabled = true;
  bool settings_enabled = true;
  bool extensions_enabled = true;
  SyncCounts counts;

  base::DictValue ToDict() const;
};

// Synchronizes bookmarks, browsing history & open tabs, reading list, settings,
// and installed extension inventory against https://browseokay.okayok.ai/api/sync
// when signed into a Browseokay account.
class BrowseokaySyncService {
 public:
  class Observer : public base::CheckedObserver {
   public:
    virtual void OnSyncStateChanged(const SyncState& state) = 0;
  };

  static BrowseokaySyncService* GetInstance();

  BrowseokaySyncService(const BrowseokaySyncService&) = delete;
  BrowseokaySyncService& operator=(const BrowseokaySyncService&) = delete;

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  SyncState GetState(Profile* profile) const;

  void SetDataTypeEnabled(Profile* profile,
                          const std::string& type,
                          bool enabled);
  void OnSignedIn(Profile* profile);
  void OnSignedOut(Profile* profile);
  void EnsurePeriodicSync(Profile* profile);
  void SyncNow(Profile* profile);
  void ClearCloudData(Profile* profile);

 private:
  struct ProfileSyncRuntime {
    ProfileSyncRuntime();
    ~ProfileSyncRuntime();
    ProfileSyncRuntime(ProfileSyncRuntime&&);
    ProfileSyncRuntime& operator=(ProfileSyncRuntime&&);

    bool syncing = false;
    uint64_t generation = 0;
    std::unique_ptr<base::RepeatingTimer> periodic_timer;
  };

  BrowseokaySyncService();
  ~BrowseokaySyncService();
  friend class base::NoDestructor<BrowseokaySyncService>;

  uint64_t CurrentGeneration(Profile* profile) const;
  bool IsStaleGeneration(Profile* profile, uint64_t gen) const;
  void NotifyObservers(Profile* profile);
  void DoSyncWithToken(base::WeakPtr<Profile> profile,
                       uint64_t generation,
                       std::string token);
  void OnPullResponse(base::WeakPtr<Profile> profile,
                      uint64_t generation,
                      std::string token,
                      std::unique_ptr<network::SimpleURLLoader> loader,
                      std::optional<std::string> body);
  void MergeRemotePayload(Profile* profile, const base::DictValue& items);
  void CollectAndPush(Profile* profile,
                      uint64_t generation,
                      std::string token);
  void OnHistoryQueried(base::WeakPtr<Profile> profile,
                        uint64_t generation,
                        std::string token,
                        base::DictValue types_payload,
                        SyncCounts counts,
                        base::ListValue open_tabs,
                        history::QueryResults results);
  void SendPutRequest(Profile* profile,
                      uint64_t generation,
                      std::string token,
                      base::DictValue types_payload,
                      SyncCounts counts);
  void OnPushResponse(base::WeakPtr<Profile> profile,
                      uint64_t generation,
                      SyncCounts counts,
                      std::unique_ptr<network::SimpleURLLoader> loader,
                      std::optional<std::string> body);
  void DoClearWithToken(base::WeakPtr<Profile> profile,
                        uint64_t generation,
                        std::string token);
  void OnClearResponse(base::WeakPtr<Profile> profile,
                       uint64_t generation,
                       std::unique_ptr<network::SimpleURLLoader> loader,
                       std::optional<std::string> body);
  void FinishWithError(Profile* profile, const std::string& error);

  std::map<std::string, ProfileSyncRuntime> runtime_by_profile_;
  base::CancelableTaskTracker history_task_tracker_;
  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<BrowseokaySyncService> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_SERVICE_H_
