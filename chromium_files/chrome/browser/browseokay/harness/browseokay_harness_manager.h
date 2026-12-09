// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_HARNESS_BROWSEOKAY_HARNESS_MANAGER_H_
#define CHROME_BROWSER_BROWSEOKAY_HARNESS_BROWSEOKAY_HARNESS_MANAGER_H_

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/process/process.h"
#include "base/scoped_observation.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/profiles/profile_observer.h"
#include "components/prefs/pref_change_registrar.h"
#include "url/gurl.h"

class Profile;

namespace browseokay {

enum class HarnessStatus {
  kIdle,
  kStarting,
  kInstalling,
  kReady,
  kError,
};

struct HarnessSnapshot {
  HarnessStatus status = HarnessStatus::kIdle;
  GURL url;              // Valid http://127.0.0.1:<port>/?token=... when kReady.
  std::string message;   // Sanitized status/error (never contains tokens).
  std::string model_id;  // Active chat model ID.
  bool signed_in = false;
};

// Manages the per-profile DeepSeek Harness (`@deepseek-ai/dsh --profile web`)
// Node.js child process launched via `launch.mjs` on an ephemeral loopback
// port and displayed in the right-hand Browseokay AI Side Panel.
class BrowseokayHarnessManager : public BrowseokayAccountService::Observer,
                                 public ProfileObserver {
 public:
  class Observer : public base::CheckedObserver {
   public:
    virtual void OnHarnessStateChanged(Profile* profile,
                                       const HarnessSnapshot& snapshot) = 0;
  };

  static BrowseokayHarnessManager* GetInstance();

  BrowseokayHarnessManager(const BrowseokayHarnessManager&) = delete;
  BrowseokayHarnessManager& operator=(const BrowseokayHarnessManager&) = delete;

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  HarnessSnapshot GetSnapshot(Profile* profile) const;
  void EnsureStarted(Profile* profile);
  void Restart(Profile* profile);
  void StopProfile(Profile* profile);
  void StopAll();

  // BrowseokayAccountService::Observer:
  void OnAccountChanged(const AccountState& state) override;

  // ProfileObserver:
  void OnProfileWillBeDestroyed(Profile* profile) override;

 private:
  struct ProfileState {
    explicit ProfileState(Profile* profile);
    ~ProfileState();

    raw_ptr<Profile> profile;
    std::unique_ptr<PrefChangeRegistrar> pref_registrar;
    HarnessSnapshot snapshot;
    uint64_t generation = 0;
    base::Process process;
  };

  struct ResolvedRuntime {
    base::FilePath node_path;
    base::FilePath harness_dir;
    base::FilePath skill_dir;
    std::string error;
  };

  friend class base::NoDestructor<BrowseokayHarnessManager>;

  BrowseokayHarnessManager();
  ~BrowseokayHarnessManager() override;

  static void OnAtExit(void* param);
  static ResolvedRuntime ResolveRuntimeOnWorker();

  ProfileState* GetOrCreateState(Profile* profile);
  void StartInternal(Profile* profile);
  void OnChatModelPrefChanged(Profile* profile);
  void OnBearerTokenResolved(base::WeakPtr<Profile> profile,
                             uint64_t generation,
                             std::string bearer_token);
  void OnRuntimeResolved(base::WeakPtr<Profile> profile,
                         uint64_t generation,
                         std::string model_id,
                         std::string bearer_token,
                         ResolvedRuntime runtime);
  void OnHarnessInstalling(base::WeakPtr<Profile> profile, uint64_t generation);
  void OnHarnessReady(base::WeakPtr<Profile> profile,
                      uint64_t generation,
                      GURL url);
  void OnHarnessExited(base::WeakPtr<Profile> profile,
                       uint64_t generation,
                       std::string error_message);

  void TrackPid(base::ProcessId pid);
  void UntrackPid(base::ProcessId pid);
  void TerminateStateProcess(ProfileState* state);
  void NotifyObservers(Profile* profile, const HarnessSnapshot& snapshot);

  std::map<Profile*, std::unique_ptr<ProfileState>> states_;
  base::ObserverList<Observer> observers_;

  base::Lock live_pids_lock_;
  std::set<base::ProcessId> live_pids_ GUARDED_BY(live_pids_lock_);

  base::WeakPtrFactory<BrowseokayHarnessManager> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_HARNESS_BROWSEOKAY_HARNESS_MANAGER_H_
