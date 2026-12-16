// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/account/browseokay_account_service.h"

#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/sync/browseokay_sync_auth_provider.h"
#include "chrome/browser/browseokay/sync/browseokay_sync_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_avatar_icon_util.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"
#include "components/signin/public/identity_manager/access_token_info.h"
#include "components/signin/public/identity_manager/account_managed_status_finder_outcome.h"
#include "components/sync/service/sync_auth_manager.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "google_apis/gaia/core_account_id.h"
#include "google_apis/gaia/gaia_id.h"
#include "google_apis/gaia/google_service_auth_error.h"
#include "net/base/url_util.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

constexpr char kSignInUrlEn[] =
    "https://browseokay.okayok.ai/auth-callback?redirect=browseokay%3A%2F%2Fauth%2Fcallback";
constexpr char kSignInUrlZh[] =
    "https://browseokay.okayok.ai/zh/auth-callback?redirect=browseokay%3A%2F%2Fauth%2Fcallback";
constexpr char kAccountPageUrlEn[] =
    "https://browseokay.okayok.ai/settings/profile?from=app";
constexpr char kAccountPageUrlZh[] =
    "https://browseokay.okayok.ai/zh/settings/profile?from=app";
constexpr char kSyncDashboardUrlEn[] =
    "https://browseokay.okayok.ai/settings/sync?from=app";
constexpr char kSyncDashboardUrlZh[] =
    "https://browseokay.okayok.ai/zh/settings/sync?from=app";
constexpr char kCreditsDashboardUrlEn[] =
    "https://browseokay.okayok.ai/settings/credits?from=app";
constexpr char kCreditsDashboardUrlZh[] =
    "https://browseokay.okayok.ai/zh/settings/credits?from=app";
constexpr char kHandoffApiUrl[] =
    "https://browseokay.okayok.ai/api/auth/desktop-handoff";
constexpr char kGetSessionUrl[] =
    "https://browseokay.okayok.ai/api/auth/get-session";
constexpr char kSignOutUrl[] =
    "https://browseokay.okayok.ai/api/auth/sign-out";

bool IsChineseLocale() {
  return g_browser_process &&
         g_browser_process->GetApplicationLocale().starts_with("zh");
}

// unused DetectImageMime removed: DecodeImageIsolated handles PNG/JPEG/WebP/GIF/AVIF.

constexpr net::NetworkTrafficAnnotationTag kAccountTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_account_sync", R"(
      semantics {
        sender: "Browseokay Account"
        description:
          "Exchanges one-time desktop sign-in handoff codes and refreshes "
          "the signed-in Browseokay user profile from browseokay.okayok.ai."
        trigger:
          "User clicks Sign in or opens Settings after signing in."
        data:
          "One-time handoff code or bearer session token."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting:
          "Only runs when the user explicitly signs into a Browseokay account."
      })");

Profile* ResolveTargetProfile(Profile* profile) {
  if (profile) {
    return profile->GetOriginalProfile();
  }
  return ProfileManager::GetLastUsedProfileIfLoaded();
}

std::string ProfileIdFor(Profile* profile) {
  Profile* resolved = ResolveTargetProfile(profile);
  return resolved ? resolved->GetPath().BaseName().AsUTF8Unsafe()
                  : std::string();
}

PrefService* ProfilePrefs(Profile* profile) {
  Profile* resolved = ResolveTargetProfile(profile);
  if (!resolved) {
    return nullptr;
  }
  EnsureProfileAccountMigrated(resolved);
  return resolved->GetPrefs();
}

std::string ReadProfileString(Profile* profile, const char* key) {
  PrefService* prefs = ProfilePrefs(profile);
  return prefs && prefs->FindPreference(key) ? prefs->GetString(key)
                                             : std::string();
}

void WriteProfileString(Profile* profile,
                        const char* key,
                        const std::string& val) {
  PrefService* prefs = ProfilePrefs(profile);
  if (prefs && prefs->FindPreference(key)) {
    prefs->SetString(key, val);
  }
}

scoped_refptr<network::SharedURLLoaderFactory> UrlLoaderFactoryFor(
    Profile* profile) {
  Profile* resolved = ResolveTargetProfile(profile);
  if (resolved && resolved->GetDefaultStoragePartition()) {
    return resolved->GetDefaultStoragePartition()
        ->GetURLLoaderFactoryForBrowserProcess();
  }
  return nullptr;
}

std::string FindOptionalString(const base::DictValue& dict, const char* key) {
  if (const std::string* s = dict.FindString(key)) {
    return *s;
  }
  return std::string();
}

}  // namespace

base::DictValue AccountState::ToDict() const {
  base::DictValue d;
  d.Set("signedIn", signed_in);
  d.Set("busy", busy);
  d.Set("profileId", profile_id);
  d.Set("userId", user_id);
  d.Set("name", name);
  d.Set("email", email);
  d.Set("avatarUrl", avatar_url);
  d.Set("avatarData", avatar_data);
  d.Set("plan", plan);
  d.Set("error", error);
  return d;
}

// static
BrowseokayAccountService* BrowseokayAccountService::GetInstance() {
  static base::NoDestructor<BrowseokayAccountService> instance;
  return instance.get();
}

BrowseokayAccountService::BrowseokayAccountService() {
  BrowseokaySyncAuthProvider::RegisterHooks(
      base::BindRepeating(
          [](BrowseokayAccountService* self,
             Profile* profile) -> syncer::SyncAccountInfo {
            const AccountState state = self->GetState(profile);
            if (!state.signed_in || state.user_id.empty()) {
              return syncer::SyncAccountInfo();
            }
            syncer::SyncAccountInfo info;
            info.account_info.gaia = GaiaId(state.user_id);
            info.account_info.account_id =
                CoreAccountId::FromGaiaId(info.account_info.gaia);
            info.account_info.email = state.email;
            info.is_sync_consented = true;
            info.managed_status =
                signin::AccountManagedStatusFinderOutcome::kConsumerNotWellKnown;
            return info;
          },
          base::Unretained(this)),
      base::BindRepeating(
          [](BrowseokayAccountService* self,
             Profile* profile,
             base::OnceCallback<void(GoogleServiceAuthError,
                                     signin::AccessTokenInfo)> callback) {
            self->GetBearerToken(
                profile,
                base::BindOnce(
                    [](base::OnceCallback<void(GoogleServiceAuthError,
                                               signin::AccessTokenInfo)> cb,
                       std::string token) {
                      if (token.empty()) {
                        std::move(cb).Run(
                            GoogleServiceAuthError::
                                FromInvalidGaiaCredentialsReason(
                                    GoogleServiceAuthError::
                                        InvalidGaiaCredentialsReason::
                                            CREDENTIALS_MISSING),
                            signin::AccessTokenInfo());
                        return;
                      }
                      std::move(cb).Run(
                          GoogleServiceAuthError::AuthErrorNone(),
                          signin::AccessTokenInfo(
                              std::move(token),
                              base::Time::Now() + base::Hours(1),
                              std::string()));
                    },
                    std::move(callback)));
          },
          base::Unretained(this)));
}

BrowseokayAccountService::~BrowseokayAccountService() = default;

void BrowseokayAccountService::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void BrowseokayAccountService::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

AccountState BrowseokayAccountService::GetState(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  AccountState s;
  s.profile_id = ProfileIdFor(target);
  if (!target) {
    return s;
  }
  auto it = runtime_by_profile_.find(s.profile_id);
  s.signed_in = AccountSignedIn(target);
  s.busy = it != runtime_by_profile_.end() && it->second.busy;
  s.user_id = ReadProfileString(target, kAccountUserIdPref);
  s.name = ReadProfileString(target, kAccountNamePref);
  s.email = ReadProfileString(target, kAccountEmailPref);
  s.avatar_url = ReadProfileString(target, kAccountAvatarUrlPref);
  s.avatar_data = ReadProfileString(target, kAccountAvatarDataPref);
  s.plan = ReadProfileString(target, kAccountPlanPref);
  s.error = it != runtime_by_profile_.end() ? it->second.last_error
                                            : std::string();
  return s;
}

bool BrowseokayAccountService::IsSignedIn(Profile* profile) const {
  return AccountSignedIn(ResolveTargetProfile(profile));
}

gfx::Image BrowseokayAccountService::GetAvatarImage(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return gfx::Image();
  }
  const std::string data_url =
      ReadProfileString(target, kAccountAvatarDataPref);
  const std::string pid = ProfileIdFor(target);
  if (!pid.empty()) {
    ProfileRuntime& rt = runtime_by_profile_[pid];
    if (!data_url.empty() && rt.cached_avatar_data == data_url &&
        !rt.cached_avatar_image.IsEmpty()) {
      return rt.cached_avatar_image;
    }
    if (data_url.empty()) {
      rt.cached_avatar_data.clear();
      rt.cached_avatar_image = gfx::Image();
      return gfx::Image();
    }
  }
  const size_t comma = data_url.find(',');
  if (comma == std::string::npos ||
      !data_url.starts_with("data:image/")) {
    return gfx::Image();
  }
  std::string raw_bytes;
  if (!base::Base64Decode(data_url.substr(comma + 1), &raw_bytes) ||
      raw_bytes.empty()) {
    return gfx::Image();
  }
  const auto span = base::as_byte_span(raw_bytes);
  SkBitmap bitmap;
  if (data_url.starts_with("data:image/png")) {
    bitmap = gfx::PNGCodec::Decode(span);
  } else if (data_url.starts_with("data:image/jpeg")) {
    bitmap = gfx::JPEGCodec::Decode(span);
  } else {
    bitmap = gfx::PNGCodec::Decode(span);
    if (bitmap.isNull()) {
      bitmap = gfx::JPEGCodec::Decode(span);
    }
  }
  if (bitmap.isNull()) {
    return gfx::Image();
  }
  gfx::Image img = gfx::Image::CreateFrom1xBitmap(bitmap);
  if (!pid.empty()) {
    runtime_by_profile_[pid].cached_avatar_data = data_url;
    runtime_by_profile_[pid].cached_avatar_image = img;
  }
  return img;
}

void BrowseokayAccountService::SetBusy(Profile* profile, bool busy) {
  const std::string pid = ProfileIdFor(profile);
  if (!pid.empty()) {
    runtime_by_profile_[pid].busy = busy;
  }
}

void BrowseokayAccountService::SetError(Profile* profile,
                                        const std::string& error) {
  const std::string pid = ProfileIdFor(profile);
  if (!pid.empty()) {
    runtime_by_profile_[pid].last_error = error;
  }
}

void BrowseokayAccountService::NotifyObservers(Profile* profile) {
  Profile* target = ResolveTargetProfile(profile);
  const AccountState state = GetState(target);
  for (Observer& obs : observers_) {
    obs.OnAccountChanged(state);
  }
  BrowseokaySyncAuthProvider::NotifyAccountStateChanged(target);
}

void BrowseokayAccountService::StartSignIn(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  pending_signin_profile_id_ = ProfileIdFor(target);
  pending_signin_time_ = base::TimeTicks::Now();
  SetError(target, "");
  NavigateParams params(
      target, GURL(IsChineseLocale() ? kSignInUrlZh : kSignInUrlEn),
      ui::PAGE_TRANSITION_LINK);
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  Navigate(&params);
}

std::string BrowseokayAccountService::TakePendingSignInProfileId() {
  if (pending_signin_profile_id_.empty()) {
    return std::string();
  }
  if ((base::TimeTicks::Now() - pending_signin_time_) > base::Minutes(10)) {
    pending_signin_profile_id_.clear();
    return std::string();
  }
  std::string pid = std::move(pending_signin_profile_id_);
  pending_signin_profile_id_.clear();
  return pid;
}

void BrowseokayAccountService::MaybeStartSessionForProfile(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile || profile->IsOffTheRecord()) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (pid.empty() || !startup_refreshed_profiles_.insert(pid).second) {
    return;
  }
  if (AccountSignedIn(target)) {
    RefreshSession(target);
    BrowseokaySyncService::GetInstance()->EnsurePeriodicSync(target);
  }
}

void BrowseokayAccountService::OpenAccountPage(Profile* profile,
                                               const std::string& section) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const bool is_zh = IsChineseLocale();
  const char* dest = is_zh ? kAccountPageUrlZh : kAccountPageUrlEn;
  if (section == "sync") {
    dest = is_zh ? kSyncDashboardUrlZh : kSyncDashboardUrlEn;
  } else if (section == "credits") {
    dest = is_zh ? kCreditsDashboardUrlZh : kCreditsDashboardUrlEn;
  }
  NavigateParams params(target, GURL(dest), ui::PAGE_TRANSITION_LINK);
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  Navigate(&params);
}

void BrowseokayAccountService::GetBearerToken(
    Profile* profile,
    base::OnceCallback<void(std::string)> done) {
  DecryptStoredToken(
      profile,
      base::BindOnce(
          [](base::OnceCallback<void(std::string)> cb,
             std::string token,
             bool /*decrypt_failed*/) {
            std::move(cb).Run(std::move(token));
          },
          std::move(done)));
}

void BrowseokayAccountService::HandleAuthCallbackUrl(Profile* profile,
                                                     const GURL& url) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const uint64_t generation = runtime_by_profile_[ProfileIdFor(target)].generation;
  std::string code;
  if (!url.is_valid() || !net::GetValueForKeyInQuery(url, "code", &code) ||
      code.empty()) {
    SetError(target, "Missing auth callback code");
    NotifyObservers(target);
    return;
  }

  auto factory = UrlLoaderFactoryFor(target);
  if (!factory) {
    SetError(target, "Network stack unavailable");
    NotifyObservers(target);
    return;
  }

  SetBusy(target, true);
  SetError(target, "");
  NotifyObservers(target);

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kHandoffApiUrl);
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  base::DictValue payload;
  payload.Set("code", code);
  std::string body_json;
  base::JSONWriter::Write(base::Value(std::move(payload)), &body_json);

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kAccountTrafficAnnotation);
  loader->AttachStringForUpload(body_json, "application/json");
  loader->SetAllowHttpErrorResults(true);
  loader->SetTimeoutDuration(base::Seconds(15));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayAccountService::OnHandoffResponse,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     generation, std::move(loader)),
      128 * 1024);
}

void BrowseokayAccountService::OnHandoffResponse(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  if (runtime_by_profile_[ProfileIdFor(target)].generation != generation) {
    return;
  }
  const int response_code =
      loader->ResponseInfo() && loader->ResponseInfo()->headers
          ? loader->ResponseInfo()->headers->response_code()
          : 0;
  if (!body) {
    SetBusy(target, false);
    SetError(target, "Failed to redeem sign-in handoff");
    NotifyObservers(target);
    return;
  }

  std::optional<base::DictValue> json =
      base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!json) {
    SetBusy(target, false);
    SetError(target, response_code >= 400
                         ? "Sign-in code rejected or expired"
                         : "Invalid handoff response");
    NotifyObservers(target);
    return;
  }

  std::string token;
  if (const base::DictValue* data = json->FindDict("data")) {
    token = FindOptionalString(*data, "token");
  }
  if (token.empty()) {
    token = FindOptionalString(*json, "token");
  }
  if (token.empty() || response_code >= 400) {
    SetBusy(target, false);
    std::string msg = FindOptionalString(*json, "message");
    SetError(target,
             msg.empty() ? "Sign-in code rejected or expired" : msg);
    NotifyObservers(target);
    return;
  }

  FetchSessionWithToken(target, generation, std::move(token),
                        /*from_handoff=*/true);
}

void BrowseokayAccountService::FetchSessionWithToken(Profile* profile,
                                                     uint64_t generation,
                                                     std::string token,
                                                     bool from_handoff) {
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  auto factory = UrlLoaderFactoryFor(target);
  if (!factory) {
    if (from_handoff) {
      SetBusy(target, false);
      SetError(target, "Network stack unavailable");
      NotifyObservers(target);
    }
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kGetSessionUrl);
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kAccountTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->SetTimeoutDuration(base::Seconds(15));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayAccountService::OnSessionResponse,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     generation, from_handoff, std::move(token),
                     std::move(loader)),
      128 * 1024);
}

void BrowseokayAccountService::OnSessionResponse(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    bool from_handoff,
    std::string token,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (runtime_by_profile_[pid].generation != generation) {
    return;
  }
  const int response_code =
      loader->ResponseInfo() && loader->ResponseInfo()->headers
          ? loader->ResponseInfo()->headers->response_code()
          : 0;

  if (!body) {
    if (response_code == net::HTTP_UNAUTHORIZED) {
      ClearStoredAccount(target);
      return;
    }
    if (from_handoff) {
      SetBusy(target, false);
      SetError(target, "Failed to load user profile");
      NotifyObservers(target);
    }
    return;
  }

  std::optional<base::Value> parsed =
      base::JSONReader::Read(*body, base::JSON_PARSE_RFC);
  const base::DictValue* json = parsed ? parsed->GetIfDict() : nullptr;
  const base::DictValue* user = json ? json->FindDict("user") : nullptr;
  if (!user && json) {
    if (const base::DictValue* data = json->FindDict("data")) {
      user = data->FindDict("user");
    }
  }

  if (!user) {
    const bool authoritative_empty_session =
        !from_handoff && response_code == net::HTTP_OK && parsed.has_value() &&
        (parsed->is_none() || parsed->is_dict());
    if (response_code == net::HTTP_UNAUTHORIZED || authoritative_empty_session) {
      ClearStoredAccount(target);
      return;
    }
    if (from_handoff) {
      SetBusy(target, false);
      SetError(target, "Session did not include a user profile");
      NotifyObservers(target);
    }
    return;
  }

  std::string user_id = FindOptionalString(*user, "id");
  std::string name = FindOptionalString(*user, "name");
  std::string email = FindOptionalString(*user, "email");
  std::string avatar_url = FindOptionalString(*user, "image");

  std::string prev_avatar_url =
      ReadProfileString(target, kAccountAvatarUrlPref);

  if (!from_handoff) {
    WriteProfileString(target, kAccountUserIdPref, user_id);
    if (!user_id.empty()) {
      WriteProfileString(target, kAccountLastUserIdPref, user_id);
    }
    WriteProfileString(target, kAccountNamePref, name);
    WriteProfileString(target, kAccountEmailPref, email);
    WriteProfileString(target, kAccountAvatarUrlPref, avatar_url);
    if (avatar_url.empty() || avatar_url != prev_avatar_url) {
      WriteProfileString(target, kAccountAvatarDataPref, "");
      runtime_by_profile_[pid].cached_avatar_data.clear();
      runtime_by_profile_[pid].cached_avatar_image = gfx::Image();
    }
    SetAccountSignedIn(target, true);
    SetBusy(target, false);
    SetError(target, "");
    NotifyObservers(target);
    FetchAvatarIfNeeded(target, generation, avatar_url);
    return;
  }

  if (!g_browser_process || !g_browser_process->os_crypt_async()) {
    SetBusy(target, false);
    SetError(target, "OSCrypt service unavailable");
    NotifyObservers(target);
    return;
  }

  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &BrowseokayAccountService::PersistTokenAndFinishSignIn,
      weak_factory_.GetWeakPtr(), target->GetWeakPtr(), generation,
      std::move(token), std::move(user_id), std::move(name), std::move(email),
      std::move(avatar_url)));
}

void BrowseokayAccountService::PersistTokenAndFinishSignIn(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    std::string token,
    std::string user_id,
    std::string name,
    std::string email,
    std::string avatar_url,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  if (runtime_by_profile_[ProfileIdFor(target)].generation != generation) {
    return;
  }
  SetBusy(target, false);
  if (!encryptor) {
    SetError(target, "Failed to acquire OS encryptor");
    NotifyObservers(target);
    return;
  }

  // Isolate accounts per Profile: if this Profile is currently bound to (or
  // previously belonged to) a different user_id, reuse any existing Profile
  // belonging to |user_id| or create a clean multi-profile instead of mixing
  // Account A's local bookmarks/history into Account B.
  const std::string active_uid = ReadProfileString(target, kAccountUserIdPref);
  const std::string last_uid =
      ReadProfileString(target, kAccountLastUserIdPref);
  const std::string prev_uid = !active_uid.empty() ? active_uid : last_uid;
  if (!prev_uid.empty() && !user_id.empty() && prev_uid != user_id &&
      g_browser_process && g_browser_process->profile_manager()) {
    SetError(target, "");
    NotifyObservers(target);
    Profile* existing_for_user = nullptr;
    for (Profile* loaded :
         g_browser_process->profile_manager()->GetLoadedProfiles()) {
      if (!loaded || loaded->IsOffTheRecord() || !loaded->IsRegularProfile()) {
        continue;
      }
      const std::string u = ReadProfileString(loaded, kAccountUserIdPref);
      const std::string lu = ReadProfileString(loaded, kAccountLastUserIdPref);
      if (u == user_id || (u.empty() && lu == user_id)) {
        existing_for_user = loaded;
        break;
      }
    }
    if (existing_for_user) {
      FinishSignInOnProfile(existing_for_user, std::move(token),
                            std::move(user_id), std::move(name),
                            std::move(email), std::move(avatar_url),
                            std::move(encryptor));
      SpaceService::GetInstance()->FocusProfileWindow(
          ProfileIdFor(existing_for_user));
      return;
    }
    const std::string display =
        !name.empty() ? name : (!email.empty() ? email : "Account");
    ProfileManager::CreateMultiProfileAsync(
        base::UTF8ToUTF16(display),
        /*icon_index=*/profiles::GetPlaceholderAvatarIndex(),
        /*is_hidden=*/false,
        base::BindOnce(&BrowseokayAccountService::OnIsolationProfileCreated,
                       weak_factory_.GetWeakPtr(), std::move(token),
                       std::move(user_id), std::move(name), std::move(email),
                       std::move(avatar_url), std::move(encryptor)));
    return;
  }

  FinishSignInOnProfile(target, std::move(token), std::move(user_id),
                        std::move(name), std::move(email),
                        std::move(avatar_url), std::move(encryptor));
}

void BrowseokayAccountService::OnIsolationProfileCreated(
    std::string token,
    std::string user_id,
    std::string name,
    std::string email,
    std::string avatar_url,
    scoped_refptr<os_crypt_async::Encryptor> encryptor,
    Profile* new_profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!new_profile) {
    return;
  }
  FinishSignInOnProfile(new_profile, std::move(token), std::move(user_id),
                        std::move(name), std::move(email),
                        std::move(avatar_url), std::move(encryptor));
  SpaceService::GetInstance()->CreateUserSpace(new_profile);
}

void BrowseokayAccountService::FinishSignInOnProfile(
    Profile* profile,
    std::string token,
    std::string user_id,
    std::string name,
    std::string email,
    std::string avatar_url,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !encryptor) {
    return;
  }
  std::optional<std::vector<uint8_t>> cipher = encryptor->EncryptString(token);
  if (!cipher) {
    SetBusy(target, false);
    SetError(target, "Failed to encrypt session token");
    NotifyObservers(target);
    return;
  }
  const std::string prev_avatar_url =
      ReadProfileString(target, kAccountAvatarUrlPref);
  WriteProfileString(target, kAccountTokenEncryptedPref,
                     base::Base64Encode(*cipher));
  WriteProfileString(target, kAccountUserIdPref, user_id);
  if (!user_id.empty()) {
    WriteProfileString(target, kAccountLastUserIdPref, user_id);
  }
  WriteProfileString(target, kAccountNamePref, name);
  WriteProfileString(target, kAccountEmailPref, email);
  WriteProfileString(target, kAccountAvatarUrlPref, avatar_url);
  const std::string pid = ProfileIdFor(target);
  if (avatar_url.empty() || avatar_url != prev_avatar_url) {
    WriteProfileString(target, kAccountAvatarDataPref, "");
    if (!pid.empty()) {
      runtime_by_profile_[pid].cached_avatar_data.clear();
      runtime_by_profile_[pid].cached_avatar_image = gfx::Image();
    }
  }
  WriteProfileString(target, kAccountPlanPref, "");
  SetAccountSignedIn(target, true);
  SetBusy(target, false);
  SetError(target, "");
  const uint64_t gen = runtime_by_profile_[pid].generation;
  NotifyObservers(target);
  FetchAvatarIfNeeded(target, gen, avatar_url);
  BrowseokaySyncService::GetInstance()->OnSignedIn(target);
}

void BrowseokayAccountService::FetchAvatarIfNeeded(
    Profile* profile,
    uint64_t generation,
    const std::string& avatar_url) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || avatar_url.empty() || !avatar_url.starts_with("https://")) {
    return;
  }
  if (avatar_url == ReadProfileString(target, kAccountAvatarUrlPref) &&
      !ReadProfileString(target, kAccountAvatarDataPref).empty()) {
    return;
  }
  auto factory = UrlLoaderFactoryFor(target);
  if (!factory) {
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(avatar_url);
  if (!request->url.is_valid()) {
    return;
  }
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Accept", "image/png,image/jpeg,image/*;q=0.5");

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kAccountTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(10));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayAccountService::OnAvatarDownloaded,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     avatar_url, generation, std::move(loader)),
      256 * 1024);
}

void BrowseokayAccountService::OnAvatarDownloaded(
    base::WeakPtr<Profile> profile,
    std::string expected_url,
    uint64_t generation,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  if (runtime_by_profile_[ProfileIdFor(target)].generation != generation) {
    return;
  }
  if (!AccountSignedIn(target) || !body || body->empty() ||
      expected_url != ReadProfileString(target, kAccountAvatarUrlPref)) {
    return;
  }
  data_decoder::DecodeImageIsolated(
      base::as_byte_span(*body), data_decoder::mojom::ImageCodec::kDefault,
      /*shrink_to_fit=*/true, data_decoder::kDefaultMaxSizeInBytes,
      gfx::Size(256, 256),
      base::BindOnce(&BrowseokayAccountService::OnAvatarDecoded,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     std::move(expected_url), generation));
}

void BrowseokayAccountService::OnAvatarDecoded(
    base::WeakPtr<Profile> profile,
    std::string expected_url,
    uint64_t generation,
    const SkBitmap& bitmap) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile || bitmap.drawsNothing()) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (runtime_by_profile_[pid].generation != generation) {
    return;
  }
  if (!AccountSignedIn(target) ||
      expected_url != ReadProfileString(target, kAccountAvatarUrlPref)) {
    return;
  }
  std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, /*discard_transparency=*/false);
  if (!png || png->empty()) {
    return;
  }
  const std::string encoded =
      "data:image/png;base64," + base::Base64Encode(*png);
  WriteProfileString(target, kAccountAvatarDataPref, encoded);
  runtime_by_profile_[pid].cached_avatar_data = encoded;
  runtime_by_profile_[pid].cached_avatar_image =
      gfx::Image::CreateFrom1xBitmap(bitmap);
  NotifyObservers(target);
}

void BrowseokayAccountService::DecryptStoredToken(
    Profile* profile,
    base::OnceCallback<void(std::string, bool)> done) {
  Profile* target = ResolveTargetProfile(profile);
  const std::string encoded =
      ReadProfileString(target, kAccountTokenEncryptedPref);
  if (!target || encoded.empty()) {
    std::move(done).Run(std::string(), false);
    return;
  }
  if (!g_browser_process || !g_browser_process->os_crypt_async()) {
    std::move(done).Run(std::string(), true);
    return;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAccountService> self,
             base::WeakPtr<Profile> target_profile,
             base::OnceCallback<void(std::string, bool)> cb) {
            if (!self || !target_profile || !g_browser_process ||
                !g_browser_process->os_crypt_async()) {
              std::move(cb).Run(std::string(), true);
              return;
            }
            g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
                &BrowseokayAccountService::OnEncryptorForDecrypt, self,
                target_profile, std::move(cb)));
          },
          weak_factory_.GetWeakPtr(), target->GetWeakPtr(), std::move(done)));
}

void BrowseokayAccountService::OnEncryptorForDecrypt(
    base::WeakPtr<Profile> profile,
    base::OnceCallback<void(std::string, bool)> done,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile) {
    std::move(done).Run(std::string(), false);
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string encoded =
      ReadProfileString(target, kAccountTokenEncryptedPref);
  if (encoded.empty()) {
    std::move(done).Run(std::string(), false);
    return;
  }
  std::optional<std::vector<uint8_t>> raw = base::Base64Decode(encoded);
  if (!encryptor || !raw) {
    std::move(done).Run(std::string(), true);
    return;
  }
  std::optional<std::string> plain = encryptor->DecryptData(*raw);
  if (!plain || plain->empty()) {
    std::move(done).Run(std::string(), true);
    return;
  }
  std::move(done).Run(*plain, false);
}

void BrowseokayAccountService::RefreshSession(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !AccountSignedIn(target)) {
    return;
  }
  const uint64_t gen = runtime_by_profile_[ProfileIdFor(target)].generation;
  DecryptStoredToken(
      target, base::BindOnce(&BrowseokayAccountService::DoRefreshWithToken,
                             weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                             gen));
}

void BrowseokayAccountService::DoRefreshWithToken(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    std::string token,
    bool decrypt_failed) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  if (runtime_by_profile_[ProfileIdFor(target)].generation != generation) {
    return;
  }
  if (token.empty()) {
    if (decrypt_failed) {
      SetError(target, "钥匙串凭据读取失败，请重新登录 Browseokay");
      NotifyObservers(target);
    }
    return;
  }
  BrowseokaySyncService::GetInstance()->EnsurePeriodicSync(target);
  FetchSessionWithToken(target, generation, std::move(token),
                        /*from_handoff=*/false);
}

void BrowseokayAccountService::SignOut(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const std::string encoded =
      ReadProfileString(target, kAccountTokenEncryptedPref);
  scoped_refptr<network::SharedURLLoaderFactory> factory =
      UrlLoaderFactoryFor(target);
  ClearStoredAccount(target);
  if (encoded.empty() || !factory || !g_browser_process ||
      !g_browser_process->os_crypt_async()) {
    return;
  }
  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      [](scoped_refptr<network::SharedURLLoaderFactory> url_factory,
         std::string cipher_b64,
         scoped_refptr<os_crypt_async::Encryptor> encryptor) {
        if (!encryptor || !url_factory) {
          return;
        }
        std::optional<std::vector<uint8_t>> raw =
            base::Base64Decode(cipher_b64);
        if (!raw) {
          return;
        }
        std::optional<std::string> plain = encryptor->DecryptData(*raw);
        if (!plain || plain->empty()) {
          return;
        }
        auto request = std::make_unique<network::ResourceRequest>();
        request->url = GURL(kSignOutUrl);
        request->method = "POST";
        request->credentials_mode = network::mojom::CredentialsMode::kOmit;
        request->headers.SetHeader("Authorization", "Bearer " + *plain);

        auto loader = network::SimpleURLLoader::Create(
            std::move(request), kAccountTrafficAnnotation);
        loader->AttachStringForUpload("{}", "application/json");
        loader->SetTimeoutDuration(base::Seconds(10));
        auto* raw_loader = loader.get();
        raw_loader->DownloadToString(
            url_factory.get(),
            base::BindOnce(
                [](std::unique_ptr<network::SimpleURLLoader> l,
                   std::optional<std::string>) {},
                std::move(loader)),
            16 * 1024);
      },
      std::move(factory), encoded));
}

void BrowseokayAccountService::ClearStoredAccount(Profile* profile,
                                                  const std::string& error) {
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  if (!pid.empty()) {
    ProfileRuntime& rt = runtime_by_profile_[pid];
    ++rt.generation;
    rt.cached_avatar_data.clear();
    rt.cached_avatar_image = gfx::Image();
    if (pending_signin_profile_id_ == pid) {
      pending_signin_profile_id_.clear();
    }
  }
  SetBusy(target, false);
  SetError(target, error);
  SetAccountSignedIn(target, false);
  WriteProfileString(target, kAccountTokenEncryptedPref, "");
  WriteProfileString(target, kAccountUserIdPref, "");
  WriteProfileString(target, kAccountNamePref, "");
  WriteProfileString(target, kAccountEmailPref, "");
  WriteProfileString(target, kAccountAvatarUrlPref, "");
  WriteProfileString(target, kAccountAvatarDataPref, "");
  WriteProfileString(target, kAccountPlanPref, "");
  NotifyObservers(target);
  BrowseokaySyncService::GetInstance()->OnSignedOut(target);
}

}  // namespace browseokay
