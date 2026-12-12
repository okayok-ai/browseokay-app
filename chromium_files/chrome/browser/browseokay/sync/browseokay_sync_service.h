// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_SERVICE_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "components/sync/base/data_type.h"
#include "components/sync/service/sync_service_observer.h"

class Profile;

namespace network {
class SimpleURLLoader;
}

namespace syncer {
class SyncService;
struct TypeEntitiesCount;
}  // namespace syncer

namespace browseokay {

struct SyncCounts {
  int bookmarks = 0;
  int history = 0;
  int tabs = 0;
  int reading_list = 0;
  int settings = 0;
  int extensions = 0;
  int passwords = 0;
  int autofill = 0;

  base::DictValue ToDict() const;
};

struct SyncState {
  bool syncing = false;
  std::string transport_state = "disabled";
  std::string profile_id;
  std::string last_synced_at;
  std::string last_error;
  bool bookmarks_enabled = true;
  bool history_enabled = true;
  bool reading_list_enabled = true;
  bool settings_enabled = true;
  bool extensions_enabled = true;
  bool passwords_enabled = true;
  bool autofill_enabled = true;
  bool using_custom_passphrase = false;
  bool encrypt_everything = false;
  bool passphrase_required = false;
  std::string passphrase_type = "keystore";
  SyncCounts counts;

  base::DictValue ToDict() const;
};

// Bridges Browseokay Settings UI and account lifecycle to Chromium's native
// syncer::SyncService (https://api.browseokay.okayok.ai/v2) with Nigori E2EE.
class BrowseokaySyncService : public syncer::SyncServiceObserver {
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
  void ScheduleNtpPush(Profile* profile);
  void SyncNow(Profile* profile);
  bool SetCustomPassphrase(Profile* profile,
                           const std::string& passphrase,
                           std::string* error_out);
  bool EnterDecryptionPassphrase(Profile* profile,
                                 const std::string& passphrase,
                                 std::string* error_out);
  void ClearCloudData(Profile* profile);

  // syncer::SyncServiceObserver:
  void OnStateChanged(syncer::SyncService* sync) override;
  void OnSyncCycleCompleted(syncer::SyncService* sync) override;
  void OnSyncShutdown(syncer::SyncService* sync) override;

 private:
  class SseStreamClient;
  struct NtpSyncRuntime;
  struct SseRuntimeState;

  struct ProfileSyncRuntime {
    ProfileSyncRuntime();
    ~ProfileSyncRuntime();
    ProfileSyncRuntime(ProfileSyncRuntime&&);
    ProfileSyncRuntime& operator=(ProfileSyncRuntime&&);

    raw_ptr<Profile> profile = nullptr;
    raw_ptr<syncer::SyncService> observed_service = nullptr;
    bool clearing_cloud_data = false;
    uint64_t generation = 0;
    std::string last_error_override;
    std::map<syncer::DataType, int> per_type_counts;
    SyncCounts counts;
    std::unique_ptr<SseRuntimeState> sse;
    std::unique_ptr<NtpSyncRuntime> ntp;
  };

  BrowseokaySyncService();
  ~BrowseokaySyncService() override;
  friend class base::NoDestructor<BrowseokaySyncService>;

  syncer::SyncService* EnsureObserved(Profile* profile);
  Profile* FindProfileForSyncService(const syncer::SyncService* sync) const;
  void RefreshCounts(Profile* profile, syncer::SyncService* sync);
  void OnEntityCountReceived(base::WeakPtr<Profile> profile,
                             uint64_t generation,
                             const syncer::TypeEntitiesCount& count);
  void NotifyObservers(Profile* profile);
  void EnsureSseConnected(Profile* profile);
  void StopSse(const std::string& profile_id);
  void StartSseWithToken(base::WeakPtr<Profile> profile,
                         uint64_t generation,
                         std::string token);
  void OnSseActivity(const std::string& profile_id, uint64_t generation);
  void OnSseEvent(const std::string& profile_id,
                  uint64_t generation,
                  bool is_reset,
                  syncer::DataTypeSet types,
                  int64_t vault_version,
                  bool vault_reset);
  void OnSseDisconnected(const std::string& profile_id, uint64_t generation);
  void ScheduleSseReconnect(const std::string& profile_id, uint64_t generation);
  void FlushPendingSseRefresh(const std::string& profile_id, uint64_t generation);
  void DoClearWithToken(base::WeakPtr<Profile> profile,
                        uint64_t generation,
                        std::string token);
  void OnClearResponse(base::WeakPtr<Profile> profile,
                       uint64_t generation,
                       std::unique_ptr<network::SimpleURLLoader> loader,
                       std::optional<std::string> body);

  void EnsureNtpObserved(Profile* profile);
  void StopNtpSync(const std::string& profile_id);
  void OnNtpPrefChanged(const std::string& profile_id);
  void ExecuteNtpPush(const std::string& profile_id, uint64_t generation);
  void OnNtpPushTokenReady(base::WeakPtr<Profile> profile,
                           uint64_t generation,
                           std::string payload_json,
                           int base_version,
                           double local_modified_at,
                           std::string token);
  void OnNtpPushResponse(base::WeakPtr<Profile> profile,
                         uint64_t generation,
                         std::string payload_json,
                         double local_modified_at,
                         std::optional<std::string> body);

  std::map<std::string, ProfileSyncRuntime> runtime_by_profile_;
  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<BrowseokaySyncService> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_SERVICE_H_
