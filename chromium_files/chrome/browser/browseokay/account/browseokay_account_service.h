// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_ACCOUNT_BROWSEOKAY_ACCOUNT_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_ACCOUNT_BROWSEOKAY_ACCOUNT_SERVICE_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/time/time.h"
#include "base/values.h"
#include "ui/gfx/image/image.h"

class GURL;
class Profile;

namespace network {
class SimpleURLLoader;
}

namespace os_crypt_async {
class Encryptor;
}

class SkBitmap;

namespace browseokay {

struct AccountState {
  bool signed_in = false;
  bool busy = false;
  std::string profile_id;
  std::string user_id;
  std::string name;
  std::string email;
  std::string avatar_url;
  std::string avatar_data;
  std::string plan;
  std::string error;

  base::DictValue ToDict() const;
};

// Manages the user's Browseokay web account session for the desktop browser.
// Exchanges one-time browseokay://auth/callback?code=... handoffs with
// browseokay.okayok.ai, encrypts the Better Auth bearer token via
// OSCryptAsync, and keeps Settings / Onboarding UIs synchronized.
class BrowseokayAccountService {
 public:
  class Observer : public base::CheckedObserver {
   public:
    virtual void OnAccountChanged(const AccountState& state) = 0;
  };

  static BrowseokayAccountService* GetInstance();

  BrowseokayAccountService(const BrowseokayAccountService&) = delete;
  BrowseokayAccountService& operator=(const BrowseokayAccountService&) = delete;

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  AccountState GetState(Profile* profile) const;
  bool IsSignedIn(Profile* profile) const;
  gfx::Image GetAvatarImage(Profile* profile) const;

  void StartSignIn(Profile* profile);
  std::string TakePendingSignInProfileId();
  void MaybeStartSessionForProfile(Profile* profile);
  void OpenAccountPage(Profile* profile,
                       const std::string& section = "profile");
  void GetBearerToken(Profile* profile,
                      base::OnceCallback<void(std::string)> done);
  void HandleAuthCallbackUrl(Profile* profile, const GURL& url);
  void RefreshSession(Profile* profile);
  void SignOut(Profile* profile);

 private:
  struct ProfileRuntime {
    bool busy = false;
    std::string last_error;
    uint64_t generation = 0;
    std::string cached_avatar_data;
    gfx::Image cached_avatar_image;
  };

  BrowseokayAccountService();
  ~BrowseokayAccountService();
  friend class base::NoDestructor<BrowseokayAccountService>;

  void SetBusy(Profile* profile, bool busy);
  void SetError(Profile* profile, const std::string& error);
  void NotifyObservers(Profile* profile);
  void PersistTokenAndFinishSignIn(
      base::WeakPtr<Profile> profile,
      uint64_t generation,
      std::string token,
      std::string user_id,
      std::string name,
      std::string email,
      std::string avatar_url,
      scoped_refptr<os_crypt_async::Encryptor> encryptor);
  void OnIsolationProfileCreated(
      std::string token,
      std::string user_id,
      std::string name,
      std::string email,
      std::string avatar_url,
      scoped_refptr<os_crypt_async::Encryptor> encryptor,
      Profile* new_profile);
  void FinishSignInOnProfile(
      Profile* profile,
      std::string token,
      std::string user_id,
      std::string name,
      std::string email,
      std::string avatar_url,
      scoped_refptr<os_crypt_async::Encryptor> encryptor);
  void OnHandoffResponse(base::WeakPtr<Profile> profile,
                         uint64_t generation,
                         std::unique_ptr<network::SimpleURLLoader> loader,
                         std::optional<std::string> body);
  void FetchSessionWithToken(Profile* profile,
                             uint64_t generation,
                             std::string token,
                             bool from_handoff);
  void OnSessionResponse(base::WeakPtr<Profile> profile,
                         uint64_t generation,
                         bool from_handoff,
                         std::string token,
                         std::unique_ptr<network::SimpleURLLoader> loader,
                         std::optional<std::string> body);
  void FetchAvatarIfNeeded(Profile* profile,
                           uint64_t generation,
                           const std::string& avatar_url);
  void OnAvatarDownloaded(base::WeakPtr<Profile> profile,
                          std::string expected_url,
                          uint64_t generation,
                          std::unique_ptr<network::SimpleURLLoader> loader,
                          std::optional<std::string> body);
  void OnAvatarDecoded(base::WeakPtr<Profile> profile,
                       std::string expected_url,
                       uint64_t generation,
                       const SkBitmap& bitmap);
  void DecryptStoredToken(Profile* profile,
                          base::OnceCallback<void(std::string, bool)> done);
  void OnEncryptorForDecrypt(
      base::WeakPtr<Profile> profile,
      base::OnceCallback<void(std::string, bool)> done,
      scoped_refptr<os_crypt_async::Encryptor> encryptor);
  void DoRefreshWithToken(base::WeakPtr<Profile> profile,
                          uint64_t generation,
                          std::string token,
                          bool decrypt_failed);
  void ClearStoredAccount(Profile* profile,
                          const std::string& error = std::string());

  mutable std::map<std::string, ProfileRuntime> runtime_by_profile_;
  std::string pending_signin_profile_id_;
  base::TimeTicks pending_signin_time_;
  std::set<std::string> startup_refreshed_profiles_;
  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<BrowseokayAccountService> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_ACCOUNT_BROWSEOKAY_ACCOUNT_SERVICE_H_
