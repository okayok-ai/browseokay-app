// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/sync/browseokay_sync_auth_provider.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "google_apis/gaia/gaia_auth_util.h"

namespace browseokay {
namespace {

struct HookRegistry {
  BrowseokaySyncAuthProvider::ActiveAccountGetter account_getter;
  BrowseokaySyncAuthProvider::AccessTokenFetcher token_fetcher;
  std::vector<raw_ptr<BrowseokaySyncAuthProvider>> instances;
};

HookRegistry& GetRegistry() {
  static base::NoDestructor<HookRegistry> registry;
  return *registry;
}

}  // namespace

// static
void BrowseokaySyncAuthProvider::RegisterHooks(
    ActiveAccountGetter account_getter,
    AccessTokenFetcher token_fetcher) {
  HookRegistry& reg = GetRegistry();
  reg.account_getter = std::move(account_getter);
  reg.token_fetcher = std::move(token_fetcher);
  if (base::SequencedTaskRunner::HasCurrentDefault()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&BrowseokaySyncAuthProvider::NotifyAccountStateChanged,
                       nullptr));
  }
}

// static
void BrowseokaySyncAuthProvider::NotifyAccountStateChanged(Profile* profile) {
  HookRegistry& reg = GetRegistry();
  std::vector<raw_ptr<BrowseokaySyncAuthProvider>> snapshot = reg.instances;
  for (BrowseokaySyncAuthProvider* provider : snapshot) {
    if (!profile || provider->profile_ == profile) {
      provider->FireAccountStateChanged();
    }
  }
}

BrowseokaySyncAuthProvider::BrowseokaySyncAuthProvider(Profile* profile)
    : profile_(profile) {
  GetRegistry().instances.push_back(this);
}

BrowseokaySyncAuthProvider::~BrowseokaySyncAuthProvider() {
  std::erase(GetRegistry().instances, this);
}

syncer::SyncAccountInfo BrowseokaySyncAuthProvider::GetActiveAccount() const {
  HookRegistry& reg = GetRegistry();
  if (!reg.account_getter) {
    return syncer::SyncAccountInfo();
  }
  return reg.account_getter.Run(profile_.get());
}

void BrowseokaySyncAuthProvider::SetAccountStateChangedCallback(
    base::RepeatingClosure callback) {
  account_state_changed_callback_ = std::move(callback);
}

void BrowseokaySyncAuthProvider::FetchAccessToken(
    base::OnceCallback<void(GoogleServiceAuthError, signin::AccessTokenInfo)>
        callback) {
  HookRegistry& reg = GetRegistry();
  if (!reg.token_fetcher) {
    std::move(callback).Run(
        GoogleServiceAuthError::FromInvalidGaiaCredentialsReason(
            GoogleServiceAuthError::InvalidGaiaCredentialsReason::
                CREDENTIALS_MISSING),
        signin::AccessTokenInfo());
    return;
  }
  reg.token_fetcher.Run(profile_.get(), std::move(callback));
}

void BrowseokaySyncAuthProvider::FireAccountStateChanged() {
  if (account_state_changed_callback_) {
    account_state_changed_callback_.Run();
  }
}

}  // namespace browseokay
