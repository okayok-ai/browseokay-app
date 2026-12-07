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
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/sync/browseokay_sync_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "net/base/url_util.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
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
    "https://browseokay.okayok.ai/sign-in?redirect=browseokay%3A%2F%2Fauth%2Fcallback";
constexpr char kSignInUrlZh[] =
    "https://browseokay.okayok.ai/zh/sign-in?redirect=browseokay%3A%2F%2Fauth%2Fcallback";
constexpr char kAccountPageUrlEn[] =
    "https://browseokay.okayok.ai/settings/profile?from=app";
constexpr char kAccountPageUrlZh[] =
    "https://browseokay.okayok.ai/zh/settings/profile?from=app";
constexpr char kSyncDashboardUrlEn[] =
    "https://browseokay.okayok.ai/settings/sync?from=app";
constexpr char kSyncDashboardUrlZh[] =
    "https://browseokay.okayok.ai/zh/settings/sync?from=app";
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

std::string DetectImageMime(const std::string& bytes) {
  if (bytes.size() >= 8 &&
      static_cast<uint8_t>(bytes[0]) == 0x89 && bytes[1] == 'P' &&
      bytes[2] == 'N' && bytes[3] == 'G') {
    return "image/png";
  }
  if (bytes.size() >= 3 &&
      static_cast<uint8_t>(bytes[0]) == 0xFF &&
      static_cast<uint8_t>(bytes[1]) == 0xD8 &&
      static_cast<uint8_t>(bytes[2]) == 0xFF) {
    return "image/jpeg";
  }
  if (bytes.size() >= 12 && bytes.substr(0, 4) == "RIFF" &&
      bytes.substr(8, 4) == "WEBP") {
    return "image/webp";
  }
  if (bytes.size() >= 6 &&
      (bytes.substr(0, 6) == "GIF87a" || bytes.substr(0, 6) == "GIF89a")) {
    return "image/gif";
  }
  return std::string();
}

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

PrefService* LocalState() {
  return g_browser_process ? g_browser_process->local_state() : nullptr;
}

std::string ReadLocalString(const char* key) {
  PrefService* prefs = LocalState();
  return prefs ? prefs->GetString(key) : std::string();
}

void WriteLocalString(const char* key, const std::string& val) {
  if (PrefService* prefs = LocalState()) {
    prefs->SetString(key, val);
  }
}

Profile* ResolveTargetProfile(Profile* profile) {
  if (profile) {
    return profile->GetOriginalProfile();
  }
  return ProfileManager::GetLastUsedProfileIfLoaded();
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

BrowseokayAccountService::BrowseokayAccountService() = default;
BrowseokayAccountService::~BrowseokayAccountService() = default;

void BrowseokayAccountService::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void BrowseokayAccountService::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

AccountState BrowseokayAccountService::GetState() const {
  AccountState s;
  s.signed_in = AccountSignedIn();
  s.busy = busy_;
  s.user_id = ReadLocalString(kAccountUserIdPref);
  s.name = ReadLocalString(kAccountNamePref);
  s.email = ReadLocalString(kAccountEmailPref);
  s.avatar_url = ReadLocalString(kAccountAvatarUrlPref);
  s.avatar_data = ReadLocalString(kAccountAvatarDataPref);
  s.plan = ReadLocalString(kAccountPlanPref);
  s.error = last_error_;
  return s;
}

gfx::Image BrowseokayAccountService::GetAvatarImage() const {
  const std::string data_url = ReadLocalString(kAccountAvatarDataPref);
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
  return gfx::Image::CreateFrom1xBitmap(bitmap);
}

void BrowseokayAccountService::NotifyObservers() {
  const AccountState state = GetState();
  for (Observer& obs : observers_) {
    obs.OnAccountChanged(state);
  }
}

void BrowseokayAccountService::StartSignIn(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  last_error_.clear();
  NavigateParams params(
      target, GURL(IsChineseLocale() ? kSignInUrlZh : kSignInUrlEn),
      ui::PAGE_TRANSITION_LINK);
  params.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
  Navigate(&params);
}

void BrowseokayAccountService::OpenAccountPage(Profile* profile,
                                               const std::string& section) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const bool is_zh = IsChineseLocale();
  const char* dest = section == "sync"
                         ? (is_zh ? kSyncDashboardUrlZh : kSyncDashboardUrlEn)
                         : (is_zh ? kAccountPageUrlZh : kAccountPageUrlEn);
  NavigateParams params(target, GURL(dest), ui::PAGE_TRANSITION_LINK);
  params.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
  Navigate(&params);
}

void BrowseokayAccountService::GetBearerToken(
    base::OnceCallback<void(std::string)> done) {
  DecryptStoredToken(std::move(done));
}

void BrowseokayAccountService::HandleAuthCallbackUrl(Profile* profile,
                                                     const GURL& url) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::string code;
  if (!url.is_valid() || !net::GetValueForKeyInQuery(url, "code", &code) ||
      code.empty()) {
    last_error_ = "Missing auth callback code";
    NotifyObservers();
    return;
  }

  auto factory = UrlLoaderFactoryFor(profile);
  if (!factory) {
    last_error_ = "Network stack unavailable";
    NotifyObservers();
    return;
  }

  busy_ = true;
  last_error_.clear();
  NotifyObservers();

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
  Profile* target = ResolveTargetProfile(profile);
  base::WeakPtr<Profile> weak_profile =
      target ? target->GetWeakPtr() : base::WeakPtr<Profile>();
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayAccountService::OnHandoffResponse,
                     weak_factory_.GetWeakPtr(), std::move(weak_profile),
                     std::move(loader)),
      128 * 1024);
}

void BrowseokayAccountService::OnHandoffResponse(
    base::WeakPtr<Profile> profile,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  const int response_code =
      loader->ResponseInfo() && loader->ResponseInfo()->headers
          ? loader->ResponseInfo()->headers->response_code()
          : 0;
  if (!body) {
    busy_ = false;
    last_error_ = "Failed to redeem sign-in handoff";
    NotifyObservers();
    return;
  }

  std::optional<base::DictValue> json =
      base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!json) {
    busy_ = false;
    last_error_ = response_code >= 400 ? "Sign-in code rejected or expired"
                                       : "Invalid handoff response";
    NotifyObservers();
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
    busy_ = false;
    std::string msg = FindOptionalString(*json, "message");
    last_error_ = msg.empty() ? "Sign-in code rejected or expired" : msg;
    NotifyObservers();
    return;
  }

  FetchSessionWithToken(profile.get(), std::move(token), /*from_handoff=*/true);
}

void BrowseokayAccountService::FetchSessionWithToken(Profile* profile,
                                                     std::string token,
                                                     bool from_handoff) {
  auto factory = UrlLoaderFactoryFor(profile);
  if (!factory) {
    if (from_handoff) {
      busy_ = false;
      last_error_ = "Network stack unavailable";
      NotifyObservers();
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
  Profile* target = ResolveTargetProfile(profile);
  base::WeakPtr<Profile> weak_profile =
      target ? target->GetWeakPtr() : base::WeakPtr<Profile>();
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayAccountService::OnSessionResponse,
                     weak_factory_.GetWeakPtr(), std::move(weak_profile),
                     from_handoff, std::move(token), std::move(loader)),
      128 * 1024);
}

void BrowseokayAccountService::OnSessionResponse(
    base::WeakPtr<Profile> profile,
    bool from_handoff,
    std::string token,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  const int response_code =
      loader->ResponseInfo() && loader->ResponseInfo()->headers
          ? loader->ResponseInfo()->headers->response_code()
          : 0;

  if (!body) {
    if (response_code == net::HTTP_UNAUTHORIZED) {
      ClearStoredAccount();
      return;
    }
    if (from_handoff) {
      busy_ = false;
      last_error_ = "Failed to load user profile";
      NotifyObservers();
    }
    return;
  }

  std::optional<base::DictValue> json =
      base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  const base::DictValue* user = json ? json->FindDict("user") : nullptr;
  if (!user && json) {
    if (const base::DictValue* data = json->FindDict("data")) {
      user = data->FindDict("user");
    }
  }

  if (!user) {
    if (!from_handoff || response_code == net::HTTP_UNAUTHORIZED) {
      ClearStoredAccount();
      return;
    }
    busy_ = false;
    last_error_ = "Session did not include a user profile";
    NotifyObservers();
    return;
  }

  std::string user_id = FindOptionalString(*user, "id");
  std::string name = FindOptionalString(*user, "name");
  std::string email = FindOptionalString(*user, "email");
  std::string avatar_url = FindOptionalString(*user, "image");

  std::string prev_avatar_url = ReadLocalString(kAccountAvatarUrlPref);

  if (!from_handoff) {
    WriteLocalString(kAccountUserIdPref, user_id);
    WriteLocalString(kAccountNamePref, name);
    WriteLocalString(kAccountEmailPref, email);
    WriteLocalString(kAccountAvatarUrlPref, avatar_url);
    if (avatar_url.empty() || avatar_url != prev_avatar_url) {
      WriteLocalString(kAccountAvatarDataPref, "");
    }
    SetAccountSignedIn(true);
    busy_ = false;
    last_error_.clear();
    NotifyObservers();
    FetchAvatarIfNeeded(profile.get(), avatar_url);
    return;
  }

  if (!g_browser_process || !g_browser_process->os_crypt_async()) {
    busy_ = false;
    last_error_ = "OSCrypt service unavailable";
    NotifyObservers();
    return;
  }

  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &BrowseokayAccountService::PersistTokenAndFinishSignIn,
      weak_factory_.GetWeakPtr(), std::move(profile), std::move(token),
      std::move(user_id), std::move(name), std::move(email),
      std::move(avatar_url)));
}

void BrowseokayAccountService::PersistTokenAndFinishSignIn(
    base::WeakPtr<Profile> profile,
    std::string token,
    std::string user_id,
    std::string name,
    std::string email,
    std::string avatar_url,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  busy_ = false;
  if (!encryptor) {
    last_error_ = "Failed to acquire OS encryptor";
    NotifyObservers();
    return;
  }
  std::optional<std::vector<uint8_t>> cipher = encryptor->EncryptString(token);
  if (!cipher) {
    last_error_ = "Failed to encrypt session token";
    NotifyObservers();
    return;
  }
  const std::string prev_avatar_url = ReadLocalString(kAccountAvatarUrlPref);
  WriteLocalString(kAccountTokenEncryptedPref, base::Base64Encode(*cipher));
  WriteLocalString(kAccountUserIdPref, user_id);
  WriteLocalString(kAccountNamePref, name);
  WriteLocalString(kAccountEmailPref, email);
  WriteLocalString(kAccountAvatarUrlPref, avatar_url);
  if (avatar_url.empty() || avatar_url != prev_avatar_url) {
    WriteLocalString(kAccountAvatarDataPref, "");
  }
  WriteLocalString(kAccountPlanPref, "");
  SetAccountSignedIn(true);
  last_error_.clear();
  NotifyObservers();
  FetchAvatarIfNeeded(profile.get(), avatar_url);
  BrowseokaySyncService::GetInstance()->OnSignedIn(profile.get());
}

void BrowseokayAccountService::FetchAvatarIfNeeded(
    Profile* profile,
    const std::string& avatar_url) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (avatar_url.empty() || !avatar_url.starts_with("https://")) {
    return;
  }
  if (avatar_url == ReadLocalString(kAccountAvatarUrlPref) &&
      !ReadLocalString(kAccountAvatarDataPref).empty()) {
    return;
  }
  auto factory = UrlLoaderFactoryFor(profile);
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
                     weak_factory_.GetWeakPtr(), avatar_url, std::move(loader)),
      256 * 1024);
}

void BrowseokayAccountService::OnAvatarDownloaded(
    std::string expected_url,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!AccountSignedIn() || !body || body->empty() ||
      expected_url != ReadLocalString(kAccountAvatarUrlPref)) {
    return;
  }
  const std::string mime = DetectImageMime(*body);
  if (mime.empty()) {
    return;
  }
  const std::string encoded =
      "data:" + mime + ";base64," + base::Base64Encode(*body);
  WriteLocalString(kAccountAvatarDataPref, encoded);
  NotifyObservers();
}

void BrowseokayAccountService::DecryptStoredToken(
    base::OnceCallback<void(std::string)> done) {
  const std::string encoded = ReadLocalString(kAccountTokenEncryptedPref);
  if (encoded.empty() || !g_browser_process ||
      !g_browser_process->os_crypt_async()) {
    std::move(done).Run(std::string());
    return;
  }
  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &BrowseokayAccountService::OnEncryptorForDecrypt,
      weak_factory_.GetWeakPtr(), std::move(done)));
}

void BrowseokayAccountService::OnEncryptorForDecrypt(
    base::OnceCallback<void(std::string)> done,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string encoded = ReadLocalString(kAccountTokenEncryptedPref);
  std::optional<std::vector<uint8_t>> raw = base::Base64Decode(encoded);
  if (!encryptor || !raw) {
    std::move(done).Run(std::string());
    return;
  }
  std::optional<std::string> plain = encryptor->DecryptData(*raw);
  std::move(done).Run(plain ? *plain : std::string());
}

void BrowseokayAccountService::RefreshSession(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!AccountSignedIn()) {
    return;
  }
  Profile* target = ResolveTargetProfile(profile);
  DecryptStoredToken(base::BindOnce(
      &BrowseokayAccountService::DoRefreshWithToken, weak_factory_.GetWeakPtr(),
      target ? target->GetWeakPtr() : base::WeakPtr<Profile>()));
}

void BrowseokayAccountService::DoRefreshWithToken(base::WeakPtr<Profile> profile,
                                                  std::string token) {
  if (token.empty()) {
    return;
  }
  BrowseokaySyncService::GetInstance()->EnsurePeriodicSync(profile.get());
  FetchSessionWithToken(profile.get(), std::move(token), /*from_handoff=*/false);
}

void BrowseokayAccountService::SignOut(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  DecryptStoredToken(base::BindOnce(
      &BrowseokayAccountService::DoSignOutWithToken, weak_factory_.GetWeakPtr(),
      target ? target->GetWeakPtr() : base::WeakPtr<Profile>()));
}

void BrowseokayAccountService::DoSignOutWithToken(base::WeakPtr<Profile> profile,
                                                  std::string token) {
  if (!token.empty()) {
    if (auto factory = UrlLoaderFactoryFor(profile.get())) {
      auto request = std::make_unique<network::ResourceRequest>();
      request->url = GURL(kSignOutUrl);
      request->method = "POST";
      request->credentials_mode = network::mojom::CredentialsMode::kOmit;
      request->headers.SetHeader("Authorization", "Bearer " + token);

      auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                     kAccountTrafficAnnotation);
      loader->AttachStringForUpload("{}", "application/json");
      loader->SetTimeoutDuration(base::Seconds(10));
      auto* raw = loader.get();
      raw->DownloadToString(
          factory.get(),
          base::BindOnce(
              [](std::unique_ptr<network::SimpleURLLoader> l,
                 std::optional<std::string>) {},
              std::move(loader)),
          16 * 1024);
    }
  }
  ClearStoredAccount();
}

void BrowseokayAccountService::ClearStoredAccount(const std::string& error) {
  busy_ = false;
  last_error_ = error;
  SetAccountSignedIn(false);
  WriteLocalString(kAccountTokenEncryptedPref, "");
  WriteLocalString(kAccountUserIdPref, "");
  WriteLocalString(kAccountNamePref, "");
  WriteLocalString(kAccountEmailPref, "");
  WriteLocalString(kAccountAvatarUrlPref, "");
  WriteLocalString(kAccountAvatarDataPref, "");
  WriteLocalString(kAccountPlanPref, "");
  NotifyObservers();
  BrowseokaySyncService::GetInstance()->OnSignedOut();
}

}  // namespace browseokay
