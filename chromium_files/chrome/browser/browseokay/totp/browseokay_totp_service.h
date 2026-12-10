// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_BROWSEOKAY_TOTP_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_BROWSEOKAY_TOTP_SERVICE_H_

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/browseokay/totp/totp_crypto.h"
#include "chrome/browser/profiles/profile_observer.h"

class GURL;
class Profile;

namespace content {
class WebContents;
}

namespace network {
class SimpleURLLoader;
}

namespace os_crypt_async {
class Encryptor;
}

namespace browseokay::totp {

struct TotpDisplayItem {
  TotpDisplayItem();
  TotpDisplayItem(const TotpDisplayItem&);
  TotpDisplayItem(TotpDisplayItem&&);
  TotpDisplayItem& operator=(const TotpDisplayItem&);
  TotpDisplayItem& operator=(TotpDisplayItem&&);
  ~TotpDisplayItem();

  std::string id;
  std::string issuer;
  std::string account;
  std::vector<std::string> domains;
  std::string code;
  int remaining_seconds = 30;
  int period = 30;
  int digits = 6;
  std::string algorithm;
  int64_t cloud_version = 0;
  bool dirty = false;
};

struct TotpDeletedItem {
  TotpDeletedItem();
  TotpDeletedItem(const TotpDeletedItem&);
  TotpDeletedItem(TotpDeletedItem&&);
  TotpDeletedItem& operator=(const TotpDeletedItem&);
  TotpDeletedItem& operator=(TotpDeletedItem&&);
  ~TotpDeletedItem();

  std::string id;
  std::string issuer;
  std::string account;
  std::vector<std::string> domains;
  int64_t deleted_at_ms = 0;
  int days_remaining = 30;
};

struct VaultStatusSnapshot {
  bool signed_in = false;
  bool cloud_sync_enabled = true;
  bool allow_agent_autofill = true;
  bool allow_agent_read_code = false;
  bool unlocked = false;
  bool has_remote_keyring = false;
  bool sync_in_progress = false;
  int key_version = 0;
  int64_t last_sync_version = 0;
  std::string sync_error;
};

// Result of inspecting a decoded otpauth:// URI before saving or updating.
struct QrImportCandidate {
  QrImportCandidate();
  QrImportCandidate(const QrImportCandidate&);
  QrImportCandidate(QrImportCandidate&&);
  QrImportCandidate& operator=(const QrImportCandidate&);
  QrImportCandidate& operator=(QrImportCandidate&&);
  ~QrImportCandidate();

  std::string raw_uri;
  std::string issuer;
  std::string account;
  std::string domain;
  std::string preview_code;
  int remaining_seconds = 30;
  bool is_exact_duplicate = false;
  bool domain_already_bound = false;
  bool is_update_existing = false;
  std::string existing_entry_id;
};

// Metadata returned to AI Agent after domain-locked 2FA autofill.
// Never contains the TOTP code or secret.
struct AgentFillResult {
  AgentFillResult();
  AgentFillResult(const AgentFillResult&);
  AgentFillResult(AgentFillResult&&);
  AgentFillResult& operator=(const AgentFillResult&);
  AgentFillResult& operator=(AgentFillResult&&);
  ~AgentFillResult();

  bool ok = false;
  bool filled = false;
  std::string issuer;
  std::string account;
  std::string domain;
  std::string input_kind;
  std::string error;
};

// Domain-locked live TOTP code returned to AI Agent only when the user
// explicitly enables `browseokay.totp.allow_agent_read_code`.
// Never contains the raw Base32 secret.
struct AgentCodeResult {
  AgentCodeResult();
  AgentCodeResult(const AgentCodeResult&);
  AgentCodeResult(AgentCodeResult&&);
  AgentCodeResult& operator=(const AgentCodeResult&);
  AgentCodeResult& operator=(AgentCodeResult&&);
  ~AgentCodeResult();

  bool ok = false;
  std::string code;
  int remaining_seconds = 0;
  std::string issuer;
  std::string account;
  std::string domain;
  std::string error;
};

// Per-profile built-in 2FA / TOTP vault service.
// Persists all secrets locally encrypted via os_crypt_async and optionally
// syncs AES-256-GCM client-encrypted entries with api.browseokay.okayok.ai.
class BrowseokayTotpService : public ProfileObserver {
 public:
  class Observer : public base::CheckedObserver {
   public:
    virtual void OnTotpVaultChanged(Profile* profile) = 0;
  };

  static BrowseokayTotpService* GetInstance();

  BrowseokayTotpService(const BrowseokayTotpService&) = delete;
  BrowseokayTotpService& operator=(const BrowseokayTotpService&) = delete;

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  void EnsureLoaded(Profile* profile, base::OnceClosure done);

  void AddFromUri(
      Profile* profile,
      std::string_view uri,
      std::string_view context_host,
      base::OnceCallback<void(int added_count, std::string summary_or_error)>
          done);

  // Inspects a decoded otpauth:// URI against the loaded vault for `profile`
  // to decide whether importing would create, update, or deduplicate an entry.
  std::optional<QrImportCandidate> InspectQrUriForImport(
      Profile* profile,
      std::string_view uri,
      std::string_view context_host) const;

  // Saves a new entry from `uri` or updates a same-account entry in place when
  // `replace_existing` is true.
  void SaveOrUpdateFromUri(
      Profile* profile,
      std::string_view uri,
      std::string_view context_host,
      bool replace_existing,
      base::OnceCallback<void(bool ok,
                              std::string entry_id,
                              std::string summary_or_error)> done);

  void AddManualEntry(
      Profile* profile,
      std::string issuer,
      std::string account,
      std::string secret_base32,
      std::vector<std::string> domains,
      int digits,
      int period,
      TotpAlgorithm algorithm,
      base::OnceCallback<void(bool ok, std::string error)> done);

  void DeleteEntry(Profile* profile,
                   std::string id,
                   base::OnceCallback<void(bool ok)> done);

  void RestoreEntry(Profile* profile,
                    std::string id,
                    base::OnceCallback<void(bool ok)> done);

  void PurgeDeletedEntryWithAuth(
      Profile* profile,
      std::string id,
      base::OnceCallback<void(bool ok, std::string error)> done);

  void PurgeAllDeletedEntriesWithAuth(
      Profile* profile,
      base::OnceCallback<void(bool ok, int purged_count, std::string error)>
          done);

  std::vector<TotpDisplayItem> GetEntriesSnapshot(Profile* profile) const;
  std::vector<TotpDeletedItem> GetDeletedEntriesSnapshot(Profile* profile) const;
  VaultStatusSnapshot GetVaultStatus(Profile* profile) const;
  bool HasEntriesForUrl(Profile* profile, const GURL& url) const;
  std::vector<TotpDisplayItem> GetMatchingEntriesForUrl(Profile* profile,
                                                        const GURL& url) const;

  void GenerateCodeForAutofill(
      Profile* profile,
      std::string entry_id,
      base::OnceCallback<void(std::string code, std::string error)> done);

  // Computes a fresh TOTP code (waiting across window boundaries <= 3s) without
  // re-triggering local biometric auth. Used immediately after an explicit UI
  // save/update confirmation click.
  void GenerateFreshCodeNoAuth(
      Profile* profile,
      std::string entry_id,
      base::OnceCallback<void(std::string code, std::string error)> done);

  // Domain-locked zero-leak autofill for Agent automation (`ego.fillTotp()`).
  // Reads WebContents::GetLastCommittedURL() directly and never returns codes.
  void FillCodeForAgent(Profile* profile,
                        base::WeakPtr<content::WebContents> web_contents,
                        std::string account_hint,
                        base::OnceCallback<void(AgentFillResult)> done);

  // Domain-locked TOTP code lookup for Agent automation (`ego.getTotpCode()`).
  // Allowed only when `browseokay.totp.allow_agent_read_code` is enabled.
  void GetCodeForAgent(Profile* profile,
                       base::WeakPtr<content::WebContents> web_contents,
                       std::string account_hint,
                       base::OnceCallback<void(AgentCodeResult)> done);

  void ExportOtpAuthUris(
      Profile* profile,
      base::OnceCallback<void(bool ok,
                              std::vector<std::string> uris,
                              std::string error)> done);

  bool IsCloudSyncEnabled(Profile* profile) const;
  void SetCloudSyncEnabled(Profile* profile, bool enabled);
  bool IsAgentAutofillAllowed(Profile* profile) const;
  void SetAgentAutofillAllowed(Profile* profile, bool allowed);
  bool IsAgentReadCodeAllowed(Profile* profile) const;
  void SetAgentReadCodeAllowed(Profile* profile, bool allowed);

  void SyncNow(Profile* profile,
               base::OnceCallback<void(bool ok, std::string error)> done);

  void OnRemoteVaultEvent(Profile* profile,
                          int64_t vault_version,
                          bool vault_reset);

  // ProfileObserver:
  void OnProfileWillBeDestroyed(Profile* profile) override;

 private:
  struct ProfileVaultState {
    ProfileVaultState();
    ~ProfileVaultState();

    raw_ptr<Profile> profile = nullptr;
    bool loaded = false;
    bool loading = false;
    bool save_pending = false;
    bool sync_in_progress = false;
    bool has_remote_keyring = false;
    bool auto_key_in_progress = false;
    bool initial_sync_done = false;
    int key_version = 0;
    int64_t last_sync_version = 0;
    std::string sync_error;
    std::optional<std::array<uint8_t, 32>> vault_key;
    std::vector<TotpEntry> entries;
    std::vector<base::OnceClosure> pending_load_callbacks;
    std::vector<base::OnceCallback<void(bool ok, std::string error)>>
        pending_auto_key_callbacks;
  };

  friend class base::NoDestructor<BrowseokayTotpService>;
  BrowseokayTotpService();
  ~BrowseokayTotpService() override;

  Profile* ResolveTargetProfile(Profile* profile) const;
  ProfileVaultState* GetOrCreateState(Profile* profile);
  const ProfileVaultState* FindState(Profile* profile) const;

  void OnDiskReadComplete(base::WeakPtr<Profile> profile_weak,
                          std::string raw_file_contents);
  void OnEncryptorForLoad(base::WeakPtr<Profile> profile_weak,
                          std::string encoded_cipher,
                          scoped_refptr<os_crypt_async::Encryptor> encryptor);
  void FinishLoad(ProfileVaultState* state);

  void SaveVault(Profile* profile);
  void OnEncryptorForSave(base::WeakPtr<Profile> profile_weak,
                          std::string plaintext_json,
                          scoped_refptr<os_crypt_async::Encryptor> encryptor);

  void AddParsedEntries(
      Profile* profile,
      std::vector<TotpEntry> parsed,
      std::string_view context_host,
      bool replace_existing,
      base::OnceCallback<void(bool ok,
                              std::string entry_id,
                              std::string summary_or_error,
                              int added_count)> done);

  void ComputeFreshCodeWithGuard(
      base::WeakPtr<Profile> profile_weak,
      std::string entry_id,
      base::OnceCallback<void(std::string code, std::string error)> done,
      bool authorized,
      std::string auth_error);

  void ComputeFreshCodeForAgent(base::WeakPtr<Profile> profile_weak,
                                base::WeakPtr<content::WebContents> web_contents,
                                std::string account_hint,
                                base::OnceCallback<void(AgentFillResult)> done);

  void ComputeCodeToReadForAgent(
      base::WeakPtr<Profile> profile_weak,
      base::WeakPtr<content::WebContents> web_contents,
      std::string account_hint,
      base::OnceCallback<void(AgentCodeResult)> done);

  void FinishExportAfterAuth(
      base::WeakPtr<Profile> profile_weak,
      base::OnceCallback<void(bool ok,
                              std::vector<std::string> uris,
                              std::string error)> done,
      bool authorized,
      std::string auth_error);

  void EnsureAutoSyncReady(
      Profile* profile,
      base::OnceCallback<void(bool ok, std::string error)> done);
  void OnTokenForAutoKey(base::WeakPtr<Profile> profile_weak,
                         std::string bearer_token);
  void OnAutoKeyResponse(base::WeakPtr<Profile> profile_weak,
                         std::unique_ptr<network::SimpleURLLoader> loader,
                         std::optional<std::string> response_body);

  void OnTokenForSync(
      base::WeakPtr<Profile> profile_weak,
      base::OnceCallback<void(bool ok, std::string error)> done,
      std::string bearer_token);
  void OnListTotpResponse(
      base::WeakPtr<Profile> profile_weak,
      std::string bearer_token,
      base::OnceCallback<void(bool ok, std::string error)> done,
      std::unique_ptr<network::SimpleURLLoader> loader,
      std::optional<std::string> response_body);
  void PushNextDirtyEntry(
      base::WeakPtr<Profile> profile_weak,
      std::string bearer_token,
      base::OnceCallback<void(bool ok, std::string error)> done);
  void OnPushEntryResponse(
      base::WeakPtr<Profile> profile_weak,
      std::string entry_id,
      bool was_delete,
      std::string bearer_token,
      base::OnceCallback<void(bool ok, std::string error)> done,
      std::unique_ptr<network::SimpleURLLoader> loader,
      std::optional<std::string> response_body);

  void TriggerInitialAutoSyncIfNeeded(Profile* profile);

  void NotifyObservers(Profile* profile);

  scoped_refptr<base::SequencedTaskRunner> file_task_runner_;
  std::map<Profile*, std::unique_ptr<ProfileVaultState>> states_;
  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<BrowseokayTotpService> weak_factory_{this};
};

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_BROWSEOKAY_TOTP_SERVICE_H_
