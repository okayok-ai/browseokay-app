// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_AUTH_PROVIDER_H_
#define CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_AUTH_PROVIDER_H_

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "components/signin/public/identity_manager/access_token_info.h"
#include "components/sync/service/sync_auth_manager.h"
#include "google_apis/gaia/google_service_auth_error.h"

class Profile;

namespace browseokay {

// Bridges Chromium's SyncAuthManager to BrowseokayAccountService without
// introducing a GN dependency cycle between //chrome/browser/sync and
// //chrome/browser/browseokay.
class BrowseokaySyncAuthProvider
    : public syncer::SyncAuthManager::CustomAuthProvider {
 public:
  using ActiveAccountGetter =
      base::RepeatingCallback<syncer::SyncAccountInfo(Profile*)>;
  using AccessTokenFetcher = base::RepeatingCallback<void(
      Profile*,
      base::OnceCallback<void(GoogleServiceAuthError,
                              signin::AccessTokenInfo)>)>;

  static void RegisterHooks(ActiveAccountGetter account_getter,
                            AccessTokenFetcher token_fetcher);
  static void NotifyAccountStateChanged(Profile* profile);

  explicit BrowseokaySyncAuthProvider(Profile* profile);
  BrowseokaySyncAuthProvider(const BrowseokaySyncAuthProvider&) = delete;
  BrowseokaySyncAuthProvider& operator=(const BrowseokaySyncAuthProvider&) =
      delete;
  ~BrowseokaySyncAuthProvider() override;

  // syncer::SyncAuthManager::CustomAuthProvider:
  syncer::SyncAccountInfo GetActiveAccount() const override;
  void SetAccountStateChangedCallback(base::RepeatingClosure callback) override;
  void FetchAccessToken(
      base::OnceCallback<void(GoogleServiceAuthError, signin::AccessTokenInfo)>
          callback) override;

 private:
  void FireAccountStateChanged();

  const raw_ptr<Profile> profile_;
  base::RepeatingClosure account_state_changed_callback_;
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SYNC_BROWSEOKAY_SYNC_AUTH_PROVIDER_H_
