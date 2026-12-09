// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"

#include <algorithm>
#include <utility>

#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/profiles/profile.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/boringssl/src/include/openssl/rand.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/browseokay/totp/totp_mac.h"
#endif

namespace browseokay::totp {
namespace {

constexpr base::FilePath::CharType kVaultFileName[] =
    FILE_PATH_LITERAL("browseokay_totp_vault.json");
constexpr char kVaultKeyringUrl[] =
    "https://api.browseokay.okayok.ai/v1/vault/keyring";
constexpr char kVaultTotpBaseUrl[] =
    "https://api.browseokay.okayok.ai/v1/vault/totp";
constexpr size_t kMaxVaultResponseBytes = 2 * 1024 * 1024;
constexpr int kDefaultPbkdf2Iterations = 210000;

constexpr net::NetworkTrafficAnnotationTag kVaultTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_totp_vault", R"(
      semantics {
        sender: "Browseokay 2FA Vault"
        description:
          "Synchronizes client-side AES-256-GCM encrypted TOTP entries and "
          "wrapped vault keys with api.browseokay.okayok.ai."
        trigger:
          "User sets up, unlocks, adds/deletes, or receives SSE sync updates "
          "for their E2EE 2FA vault."
        data:
          "Wrapped vault key, PBKDF2 salt/iterations, and AES-GCM ciphertext."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Managed inside chrome://settings/authenticator."
      })");

int64_t NowMillis() {
  return base::Time::Now().InMillisecondsSinceUnixEpoch();
}

int64_t NowSeconds() {
  return static_cast<int64_t>(base::Time::Now().InSecondsFSinceUnixEpoch());
}

std::string NormalizeDomain(std::string_view host) {
  std::string s = base::ToLowerASCII(base::TrimWhitespaceASCII(host, base::TRIM_ALL));
  while (!s.empty() && s.back() == '.') {
    s.pop_back();
  }
  return s;
}

std::string DomainKeyForHost(std::string_view host) {
  std::string norm = NormalizeDomain(host);
  if (norm.empty()) {
    return "";
  }
  if (norm == "localhost" || norm == "127.0.0.1" || norm == "::1") {
    return norm;
  }
  std::string reg = net::registry_controlled_domains::GetDomainAndRegistry(
      norm, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return reg.empty() ? norm : reg;
}

bool DomainMatchesUrl(std::string_view bound_domain, const GURL& url) {
  if (!url.is_valid() || (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIs("chrome"))) {
    return false;
  }
  std::string norm_bound = NormalizeDomain(bound_domain);
  if (norm_bound.empty()) {
    return false;
  }
  std::string url_host = NormalizeDomain(url.host());
  if (url_host.empty()) {
    return false;
  }
  if (url_host == norm_bound) {
    return true;
  }
  std::string url_reg = DomainKeyForHost(url_host);
  std::string bound_reg = DomainKeyForHost(norm_bound);
  return !url_reg.empty() && url_reg == bound_reg;
}

std::string ReadVaultFileOnWorker(const base::FilePath& path) {
  std::string content;
  if (!base::ReadFileToString(path, &content)) {
    return std::string();
  }
  return content;
}

void WriteVaultFileOnWorker(const base::FilePath& path, std::string content) {
  base::WriteFile(path, content);
}

base::DictValue EntryToJsonDict(const TotpEntry& e, bool include_sync_fields) {
  base::DictValue d;
  d.Set("issuer", e.issuer);
  d.Set("account", e.account);
  d.Set("secret", e.secret_base32);
  d.Set("digits", e.digits);
  d.Set("period", e.period);
  d.Set("algorithm", AlgorithmToString(e.algorithm));
  base::ListValue doms;
  for (const std::string& dom : e.domains) {
    doms.Append(dom);
  }
  d.Set("domains", std::move(doms));
  if (!e.notes.empty()) {
    d.Set("notes", e.notes);
  }
  d.Set("created_at_ms", static_cast<double>(e.created_at_ms));
  d.Set("updated_at_ms", static_cast<double>(e.updated_at_ms));
  if (include_sync_fields) {
    d.Set("id", e.id);
    d.Set("cloud_version", static_cast<double>(e.cloud_version));
    d.Set("dirty", e.dirty);
    d.Set("deleted", e.deleted);
  }
  return d;
}

std::optional<TotpEntry> EntryFromJsonDict(const base::DictValue& d,
                                           std::string_view fallback_id) {
  const std::string* secret = d.FindString("secret");
  if (!secret || !Base32Decode(*secret)) {
    return std::nullopt;
  }
  TotpEntry e;
  if (const std::string* id = d.FindString("id"); id && !id->empty()) {
    e.id = *id;
  } else if (!fallback_id.empty()) {
    e.id = std::string(fallback_id);
  } else {
    e.id = GenerateRandomId();
  }
  if (const std::string* iss = d.FindString("issuer")) {
    e.issuer = *iss;
  }
  if (const std::string* acc = d.FindString("account")) {
    e.account = *acc;
  }
  e.secret_base32 = Base32Encode(*Base32Decode(*secret));
  e.digits = d.FindInt("digits").value_or(6);
  if (e.digits != 6 && e.digits != 7 && e.digits != 8) {
    e.digits = 6;
  }
  e.period = d.FindInt("period").value_or(30);
  if (e.period < 5 || e.period > 300) {
    e.period = 30;
  }
  if (const std::string* alg = d.FindString("algorithm")) {
    e.algorithm = AlgorithmFromString(*alg);
  }
  if (const base::ListValue* doms = d.FindList("domains")) {
    for (const base::Value& v : *doms) {
      if (v.is_string() && !v.GetString().empty()) {
        e.domains.push_back(NormalizeDomain(v.GetString()));
      }
    }
  }
  if (const std::string* notes = d.FindString("notes")) {
    e.notes = *notes;
  }
  if (auto ts = d.FindDouble("created_at_ms")) {
    e.created_at_ms = static_cast<int64_t>(*ts);
  }
  if (auto ts = d.FindDouble("updated_at_ms")) {
    e.updated_at_ms = static_cast<int64_t>(*ts);
  }
  if (auto ver = d.FindDouble("cloud_version")) {
    e.cloud_version = static_cast<int64_t>(*ver);
  }
  e.dirty = d.FindBool("dirty").value_or(false);
  e.deleted = d.FindBool("deleted").value_or(false);
  return e;
}

int HttpStatusCode(const network::SimpleURLLoader* loader) {
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    return loader->ResponseInfo()->headers->response_code();
  }
  return 0;
}

std::string ExtractServerError(const std::optional<std::string>& body,
                               int status) {
  if (body && !body->empty()) {
    if (auto dict = base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC)) {
      if (const std::string* msg = dict->FindString("message");
          msg && !msg->empty()) {
        return *msg;
      }
      if (const std::string* code = dict->FindString("error");
          code && !code->empty()) {
        return *code;
      }
    }
  }
  if (status > 0) {
    return "HTTP " + base::NumberToString(status);
  }
  return "网络请求失败";
}

scoped_refptr<network::SharedURLLoaderFactory> UrlLoaderFactoryFor(
    Profile* profile) {
  if (!profile) {
    return nullptr;
  }
  if (auto* sp = profile->GetDefaultStoragePartition()) {
    return sp->GetURLLoaderFactoryForBrowserProcess();
  }
  return nullptr;
}

}  // namespace

TotpDisplayItem::TotpDisplayItem() = default;
TotpDisplayItem::TotpDisplayItem(const TotpDisplayItem&) = default;
TotpDisplayItem::TotpDisplayItem(TotpDisplayItem&&) = default;
TotpDisplayItem& TotpDisplayItem::operator=(const TotpDisplayItem&) = default;
TotpDisplayItem& TotpDisplayItem::operator=(TotpDisplayItem&&) = default;
TotpDisplayItem::~TotpDisplayItem() = default;

BrowseokayTotpService::ProfileVaultState::ProfileVaultState() = default;
BrowseokayTotpService::ProfileVaultState::~ProfileVaultState() = default;

// static
BrowseokayTotpService* BrowseokayTotpService::GetInstance() {
  static base::NoDestructor<BrowseokayTotpService> instance;
  return instance.get();
}

BrowseokayTotpService::BrowseokayTotpService()
    : file_task_runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::BLOCK_SHUTDOWN})) {}

BrowseokayTotpService::~BrowseokayTotpService() = default;

void BrowseokayTotpService::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void BrowseokayTotpService::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

Profile* BrowseokayTotpService::ResolveTargetProfile(Profile* profile) const {
  return profile ? profile->GetOriginalProfile() : nullptr;
}

BrowseokayTotpService::ProfileVaultState*
BrowseokayTotpService::GetOrCreateState(Profile* profile) {
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return nullptr;
  }
  auto it = states_.find(target);
  if (it != states_.end()) {
    return it->second.get();
  }
  auto owned = std::make_unique<ProfileVaultState>();
  ProfileVaultState* ptr = owned.get();
  ptr->profile = target;
  target->AddObserver(this);
  states_.emplace(target, std::move(owned));
  return ptr;
}

const BrowseokayTotpService::ProfileVaultState* BrowseokayTotpService::FindState(
    Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return nullptr;
  }
  auto it = states_.find(target);
  return it != states_.end() ? it->second.get() : nullptr;
}

void BrowseokayTotpService::EnsureLoaded(Profile* profile,
                                         base::OnceClosure done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state) {
    if (done) {
      std::move(done).Run();
    }
    return;
  }
  if (state->loaded) {
    if (done) {
      std::move(done).Run();
    }
    return;
  }
  if (done) {
    state->pending_load_callbacks.push_back(std::move(done));
  }
  if (state->loading) {
    return;
  }
  state->loading = true;
  const base::FilePath vault_path =
      state->profile->GetPath().Append(kVaultFileName);
  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&ReadVaultFileOnWorker, vault_path),
      base::BindOnce(&BrowseokayTotpService::OnDiskReadComplete,
                     weak_factory_.GetWeakPtr(),
                     state->profile->GetWeakPtr()));
}

void BrowseokayTotpService::OnDiskReadComplete(
    base::WeakPtr<Profile> profile_weak,
    std::string raw_file_contents) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state) {
    return;
  }

  std::string encoded_cipher;
  if (!raw_file_contents.empty()) {
    if (auto dict = base::JSONReader::ReadDict(raw_file_contents,
                                               base::JSON_PARSE_RFC)) {
      if (const std::string* enc = dict->FindString("encrypted_payload")) {
        encoded_cipher = *enc;
      }
    }
  }

  if (encoded_cipher.empty() || !g_browser_process ||
      !g_browser_process->os_crypt_async()) {
    FinishLoad(state);
    return;
  }

  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &BrowseokayTotpService::OnEncryptorForLoad, weak_factory_.GetWeakPtr(),
      profile_weak, std::move(encoded_cipher)));
}

void BrowseokayTotpService::OnEncryptorForLoad(
    base::WeakPtr<Profile> profile_weak,
    std::string encoded_cipher,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state) {
    return;
  }

  if (encryptor) {
    std::optional<std::vector<uint8_t>> raw_cipher =
        base::Base64Decode(encoded_cipher);
    if (raw_cipher) {
      std::optional<std::string> plain_json =
          encryptor->DecryptData(*raw_cipher);
      if (plain_json) {
        if (auto root = base::JSONReader::ReadDict(*plain_json,
                                                   base::JSON_PARSE_RFC)) {
          state->key_version = root->FindInt("key_version").value_or(0);
          if (auto lsv = root->FindDouble("last_sync_version")) {
            state->last_sync_version = static_cast<int64_t>(*lsv);
          }
          if (const std::string* vk_b64 = root->FindString("vault_key_b64")) {
            if (auto vk = base::Base64Decode(*vk_b64); vk && vk->size() == 32) {
              std::array<uint8_t, 32> key_arr{};
              std::copy(vk->begin(), vk->end(), key_arr.begin());
              state->vault_key = key_arr;
            }
          }
          if (const base::ListValue* list = root->FindList("entries")) {
            state->entries.clear();
            for (const base::Value& item : *list) {
              if (!item.is_dict()) {
                continue;
              }
              if (auto entry = EntryFromJsonDict(item.GetDict(), "")) {
                state->entries.push_back(std::move(*entry));
              }
            }
          }
        }
      }
    }
  }

  FinishLoad(state);
}

void BrowseokayTotpService::FinishLoad(ProfileVaultState* state) {
  state->loading = false;
  state->loaded = true;
  std::vector<base::OnceClosure> callbacks;
  callbacks.swap(state->pending_load_callbacks);
  for (auto& cb : callbacks) {
    if (cb) {
      std::move(cb).Run();
    }
  }
  NotifyObservers(state->profile);
}

void BrowseokayTotpService::SaveVault(Profile* profile) {
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state || !g_browser_process || !g_browser_process->os_crypt_async()) {
    return;
  }

  base::DictValue root;
  root.Set("key_version", state->key_version);
  root.Set("last_sync_version", static_cast<double>(state->last_sync_version));
  if (state->vault_key) {
    root.Set("vault_key_b64", base::Base64Encode(*state->vault_key));
  }
  base::ListValue entries_list;
  for (const TotpEntry& e : state->entries) {
    entries_list.Append(EntryToJsonDict(e, /*include_sync_fields=*/true));
  }
  root.Set("entries", std::move(entries_list));

  std::optional<std::string> plaintext = base::WriteJson(root);
  if (!plaintext) {
    return;
  }
  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &BrowseokayTotpService::OnEncryptorForSave, weak_factory_.GetWeakPtr(),
      state->profile->GetWeakPtr(), std::move(*plaintext)));
}

void BrowseokayTotpService::OnEncryptorForSave(
    base::WeakPtr<Profile> profile_weak,
    std::string plaintext_json,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  Profile* profile = profile_weak.get();
  if (!profile || !encryptor) {
    return;
  }
  std::optional<std::vector<uint8_t>> cipher =
      encryptor->EncryptString(plaintext_json);
  if (!cipher) {
    return;
  }
  base::DictValue wrapper;
  wrapper.Set("version", 1);
  wrapper.Set("encrypted_payload", base::Base64Encode(*cipher));
  std::optional<std::string> out = base::WriteJson(wrapper);
  if (!out) {
    return;
  }
  const base::FilePath vault_path =
      profile->GetOriginalProfile()->GetPath().Append(kVaultFileName);
  file_task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&WriteVaultFileOnWorker, vault_path,
                                std::move(*out)));
}

void BrowseokayTotpService::AddFromUri(
    Profile* profile,
    std::string_view uri,
    std::string_view context_host,
    base::OnceCallback<void(int added_count, std::string summary_or_error)>
        done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::vector<TotpEntry> parsed;
  if (base::StartsWith(base::TrimWhitespaceASCII(uri, base::TRIM_ALL),
                       "otpauth-migration://",
                       base::CompareCase::INSENSITIVE_ASCII)) {
    parsed = ParseOtpAuthMigrationUri(uri);
  } else if (auto single = ParseOtpAuthUri(uri)) {
    parsed.push_back(std::move(*single));
  }

  if (parsed.empty()) {
    std::move(done).Run(0, "未识别到有效的 2FA（otpauth://）密钥内容");
    return;
  }

  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(0, "无效的浏览器配置文件");
    return;
  }
  std::string host_copy(context_host);
  EnsureLoaded(
      target,
      base::BindOnce(&BrowseokayTotpService::AddParsedEntries,
                     weak_factory_.GetWeakPtr(), target, std::move(parsed),
                     std::move(host_copy), std::move(done)));
}

void BrowseokayTotpService::AddParsedEntries(
    Profile* profile,
    std::vector<TotpEntry> parsed,
    std::string_view context_host,
    base::OnceCallback<void(int added_count, std::string summary_or_error)>
        done) {
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state) {
    std::move(done).Run(0, "无法初始化本地密钥库");
    return;
  }

  const std::string domain_to_attach = DomainKeyForHost(context_host);
  int added = 0;
  std::vector<std::string> labels;
  const int64_t now = NowMillis();

  for (TotpEntry& candidate : parsed) {
    if (!domain_to_attach.empty()) {
      candidate.domains.push_back(domain_to_attach);
    }
    auto existing_it = std::ranges::find_if(
        state->entries, [&](const TotpEntry& existing) {
          return !existing.deleted &&
                 existing.secret_base32 == candidate.secret_base32 &&
                 existing.issuer == candidate.issuer &&
                 existing.account == candidate.account;
        });
    if (existing_it != state->entries.end()) {
      if (!domain_to_attach.empty() &&
          !std::ranges::contains(existing_it->domains, domain_to_attach)) {
        existing_it->domains.push_back(domain_to_attach);
        existing_it->updated_at_ms = now;
        existing_it->dirty = true;
      }
      continue;
    }

    candidate.id = GenerateRandomId();
    candidate.created_at_ms = now;
    candidate.updated_at_ms = now;
    candidate.dirty = true;
    candidate.deleted = false;
    labels.push_back(candidate.issuer.empty()
                         ? candidate.account
                         : (candidate.issuer + " (" + candidate.account + ")"));
    state->entries.push_back(std::move(candidate));
    ++added;
  }

  SaveVault(profile);
  NotifyObservers(profile);
  if (state->vault_key && added > 0) {
    SyncNow(profile, base::DoNothing());
  }

  if (added == 0) {
    std::move(done).Run(0, "该 2FA 账号已存在，已自动补充当前域名绑定");
    return;
  }
  std::string summary = "已添加 " + base::NumberToString(added) +
                        " 个 2FA 账号：" + base::JoinString(labels, "、");
  std::move(done).Run(added, std::move(summary));
}

void BrowseokayTotpService::AddManualEntry(
    Profile* profile,
    std::string issuer,
    std::string account,
    std::string secret_base32,
    std::vector<std::string> domains,
    int digits,
    int period,
    TotpAlgorithm algorithm,
    base::OnceCallback<void(bool ok, std::string error)> done) {
  auto decoded = Base32Decode(secret_base32);
  if (!decoded) {
    std::move(done).Run(false, "Base32 密钥格式无效");
    return;
  }
  TotpEntry entry;
  entry.issuer = std::string(base::TrimWhitespaceASCII(issuer, base::TRIM_ALL));
  entry.account =
      std::string(base::TrimWhitespaceASCII(account, base::TRIM_ALL));
  if (entry.issuer.empty() && entry.account.empty()) {
    std::move(done).Run(false, "请填写服务名称或账号");
    return;
  }
  if (entry.issuer.empty()) {
    entry.issuer = entry.account;
  }
  entry.secret_base32 = Base32Encode(*decoded);
  entry.digits = (digits == 7 || digits == 8) ? digits : 6;
  entry.period = (period >= 5 && period <= 300) ? period : 30;
  entry.algorithm = algorithm;
  for (const std::string& d : domains) {
    std::string norm = DomainKeyForHost(d);
    if (!norm.empty() && !std::ranges::contains(entry.domains, norm)) {
      entry.domains.push_back(std::move(norm));
    }
  }

  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, "无效的配置文件");
    return;
  }
  std::vector<TotpEntry> list;
  list.push_back(std::move(entry));
  EnsureLoaded(
      target,
      base::BindOnce(&BrowseokayTotpService::AddParsedEntries,
                     weak_factory_.GetWeakPtr(), target, std::move(list),
                     std::string(),
                     base::BindOnce(
                         [](base::OnceCallback<void(bool, std::string)> cb,
                            int added_count, std::string msg) {
                           std::move(cb).Run(
                               added_count > 0,
                               added_count > 0 ? std::string() : std::move(msg));
                         },
                         std::move(done))));
}

void BrowseokayTotpService::DeleteEntry(
    Profile* profile,
    std::string id,
    base::OnceCallback<void(bool ok)> done) {
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false);
    return;
  }
  EnsureLoaded(
      target,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayTotpService> self,
             base::WeakPtr<Profile> p_weak, std::string target_id,
             base::OnceCallback<void(bool)> cb) {
            Profile* p = p_weak.get();
            if (!self || !p) {
              std::move(cb).Run(false);
              return;
            }
            ProfileVaultState* state = self->GetOrCreateState(p);
            if (!state) {
              std::move(cb).Run(false);
              return;
            }
            bool found = false;
            for (auto it = state->entries.begin(); it != state->entries.end();
                 ++it) {
              if (it->id == target_id) {
                found = true;
                if (it->cloud_version > 0 || state->vault_key.has_value()) {
                  it->deleted = true;
                  it->dirty = true;
                  it->updated_at_ms = NowMillis();
                } else {
                  state->entries.erase(it);
                }
                break;
              }
            }
            if (found) {
              self->SaveVault(p);
              self->NotifyObservers(p);
              if (state->vault_key) {
                self->SyncNow(p, base::DoNothing());
              }
            }
            std::move(cb).Run(found);
          },
          weak_factory_.GetWeakPtr(), target->GetWeakPtr(), std::move(id),
          std::move(done)));
}

std::vector<TotpDisplayItem> BrowseokayTotpService::GetEntriesSnapshot(
    Profile* profile) const {
  std::vector<TotpDisplayItem> out;
  const ProfileVaultState* state = FindState(profile);
  if (!state) {
    return out;
  }
  const int64_t now_s = NowSeconds();
  for (const TotpEntry& e : state->entries) {
    if (e.deleted) {
      continue;
    }
    TotpDisplayItem item;
    item.id = e.id;
    item.issuer = e.issuer;
    item.account = e.account;
    item.domains = e.domains;
    item.digits = e.digits;
    item.period = e.period;
    item.algorithm = AlgorithmToString(e.algorithm);
    item.cloud_version = e.cloud_version;
    item.dirty = e.dirty;
    if (auto res = ComputeTotp(e, now_s)) {
      item.code = std::move(res->code);
      item.remaining_seconds = res->remaining_seconds;
    }
    out.push_back(std::move(item));
  }
  return out;
}

VaultStatusSnapshot BrowseokayTotpService::GetVaultStatus(
    Profile* profile) const {
  VaultStatusSnapshot snap;
  Profile* target = ResolveTargetProfile(profile);
  snap.signed_in =
      target ? BrowseokayAccountService::GetInstance()->IsSignedIn(target)
             : false;
  if (const ProfileVaultState* state = FindState(target)) {
    snap.unlocked = state->vault_key.has_value();
    snap.has_remote_keyring = state->has_remote_keyring || state->key_version > 0;
    snap.sync_in_progress = state->sync_in_progress;
    snap.key_version = state->key_version;
    snap.last_sync_version = state->last_sync_version;
    snap.sync_error = state->sync_error;
  }
  return snap;
}

bool BrowseokayTotpService::HasEntriesForUrl(Profile* profile,
                                             const GURL& url) const {
  return !GetMatchingEntriesForUrl(profile, url).empty();
}

std::vector<TotpDisplayItem> BrowseokayTotpService::GetMatchingEntriesForUrl(
    Profile* profile,
    const GURL& url) const {
  std::vector<TotpDisplayItem> matches;
  const ProfileVaultState* state = FindState(profile);
  if (!state) {
    return matches;
  }
  const int64_t now_s = NowSeconds();
  for (const TotpEntry& e : state->entries) {
    if (e.deleted) {
      continue;
    }
    bool hit = false;
    for (const std::string& d : e.domains) {
      if (DomainMatchesUrl(d, url)) {
        hit = true;
        break;
      }
    }
    if (!hit) {
      continue;
    }
    TotpDisplayItem item;
    item.id = e.id;
    item.issuer = e.issuer;
    item.account = e.account;
    item.domains = e.domains;
    item.digits = e.digits;
    item.period = e.period;
    item.algorithm = AlgorithmToString(e.algorithm);
    if (auto res = ComputeTotp(e, now_s)) {
      item.code = std::move(res->code);
      item.remaining_seconds = res->remaining_seconds;
    }
    matches.push_back(std::move(item));
  }
  return matches;
}

void BrowseokayTotpService::GenerateCodeForAutofill(
    Profile* profile,
    std::string entry_id,
    base::OnceCallback<void(std::string code, std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run("", "无效的配置文件");
    return;
  }
  const bool require_touch =
      target->GetPrefs() &&
      target->GetPrefs()->GetBoolean(kTotpRequireTouchIdPref);
#if BUILDFLAG(IS_MAC)
  if (require_touch) {
    AuthenticateWithTouchId(
        "验证身份以自动填入 2FA 验证码",
        base::BindOnce(&BrowseokayTotpService::ComputeFreshCodeWithGuard,
                       weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                       std::move(entry_id), std::move(done)));
    return;
  }
#endif
  ComputeFreshCodeWithGuard(target->GetWeakPtr(), std::move(entry_id),
                            std::move(done), true, "");
}

void BrowseokayTotpService::ComputeFreshCodeWithGuard(
    base::WeakPtr<Profile> profile_weak,
    std::string entry_id,
    base::OnceCallback<void(std::string code, std::string error)> done,
    bool authorized,
    std::string auth_error) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!authorized) {
    std::move(done).Run("", auth_error.empty() ? "身份验证失败" : auth_error);
    return;
  }
  Profile* profile = profile_weak.get();
  const ProfileVaultState* state = FindState(profile);
  if (!profile || !state) {
    std::move(done).Run("", "2FA 验证器未加载");
    return;
  }
  auto it = std::ranges::find_if(state->entries, [&](const TotpEntry& e) {
    return !e.deleted && e.id == entry_id;
  });
  if (it == state->entries.end()) {
    std::move(done).Run("", "未找到对应的 2FA 账号");
    return;
  }

  auto res = ComputeTotp(*it, NowSeconds());
  if (!res) {
    std::move(done).Run("", "无法生成 TOTP 验证码");
    return;
  }

  // Expiry guard: if <3s remain in the current window, wait until the next
  // window begins so autofilled codes are guaranteed fresh.
  if (res->remaining_seconds <= 3) {
    const int wait_secs = res->remaining_seconds + 1;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&BrowseokayTotpService::ComputeFreshCodeWithGuard,
                       weak_factory_.GetWeakPtr(), profile_weak,
                       std::move(entry_id), std::move(done), true,
                       std::string()),
        base::Seconds(wait_secs));
    return;
  }

  std::move(done).Run(std::move(res->code), "");
}

void BrowseokayTotpService::ExportOtpAuthUris(
    Profile* profile,
    base::OnceCallback<void(bool ok,
                            std::vector<std::string> uris,
                            std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, {}, "无效的配置文件");
    return;
  }
  const bool require_touch =
      target->GetPrefs() &&
      target->GetPrefs()->GetBoolean(kTotpRequireTouchIdPref);
#if BUILDFLAG(IS_MAC)
  if (require_touch) {
    AuthenticateWithTouchId(
        "验证身份以导出 2FA 密钥备份",
        base::BindOnce(&BrowseokayTotpService::FinishExportAfterAuth,
                       weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                       std::move(done)));
    return;
  }
#endif
  FinishExportAfterAuth(target->GetWeakPtr(), std::move(done), true, "");
}

void BrowseokayTotpService::FinishExportAfterAuth(
    base::WeakPtr<Profile> profile_weak,
    base::OnceCallback<void(bool ok,
                            std::vector<std::string> uris,
                            std::string error)> done,
    bool authorized,
    std::string auth_error) {
  if (!authorized) {
    std::move(done).Run(false, {},
                        auth_error.empty() ? "身份验证失败" : auth_error);
    return;
  }
  const ProfileVaultState* state = FindState(profile_weak.get());
  if (!state) {
    std::move(done).Run(false, {}, "2FA 验证器未加载");
    return;
  }
  std::vector<std::string> uris;
  for (const TotpEntry& e : state->entries) {
    if (!e.deleted) {
      uris.push_back(SerializeOtpAuthUri(e));
    }
  }
  std::move(done).Run(true, std::move(uris), "");
}

void BrowseokayTotpService::SetupCloudVault(
    Profile* profile,
    std::string passphrase,
    base::OnceCallback<void(bool ok,
                            std::string recovery_key,
                            std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (passphrase.size() < 8) {
    std::move(done).Run(false, "", "主密码长度至少需要 8 位字符");
    return;
  }
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, "", "无效的配置文件");
    return;
  }
  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target,
      base::BindOnce(&BrowseokayTotpService::OnTokenForSetupVault,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     std::move(passphrase), std::move(done)));
}

void BrowseokayTotpService::OnTokenForSetupVault(
    base::WeakPtr<Profile> profile_weak,
    std::string passphrase,
    base::OnceCallback<void(bool ok,
                            std::string recovery_key,
                            std::string error)> done,
    std::string bearer_token) {
  Profile* profile = profile_weak.get();
  auto factory = UrlLoaderFactoryFor(profile);
  if (!profile || !factory) {
    std::move(done).Run(false, "", "网络服务不可用");
    return;
  }
  if (bearer_token.empty()) {
    std::move(done).Run(false, "", "请先登录 Browseokay 账号后再开启云端同步");
    return;
  }

  std::array<uint8_t, 32> vault_key{};
  std::array<uint8_t, 16> salt{};
  RAND_bytes(vault_key.data(), vault_key.size());
  RAND_bytes(salt.data(), salt.size());

  const std::string recovery_key = GenerateRecoveryKey();
  const std::string norm_recovery = NormalizeRecoveryKey(recovery_key);

  const auto pass_wrap_key =
      DeriveKeyPbkdf2Sha256(passphrase, salt, kDefaultPbkdf2Iterations);
  const auto rec_wrap_key =
      DeriveKeyPbkdf2Sha256(norm_recovery, salt, kDefaultPbkdf2Iterations);

  const std::string vk_b64 = base::Base64Encode(vault_key);
  auto wrapped_pass =
      Aes256GcmEncrypt(pass_wrap_key, vk_b64, "browseokay-vault-keyring-v1");
  auto wrapped_rec =
      Aes256GcmEncrypt(rec_wrap_key, vk_b64, "browseokay-vault-recovery-v1");
  if (!wrapped_pass || !wrapped_rec) {
    std::move(done).Run(false, "", "本地密钥派生失败");
    return;
  }

  base::DictValue body;
  body.Set("kdf_algo", "pbkdf2-sha256");
  body.Set("kdf_salt", base::Base64Encode(salt));
  body.Set("kdf_iterations", kDefaultPbkdf2Iterations);
  body.Set("wrapped_vault_key", wrapped_pass->ciphertext_b64);
  body.Set("wrapped_vault_key_nonce", wrapped_pass->nonce_b64);
  body.Set("recovery_wrapped_key", wrapped_rec->ciphertext_b64);
  body.Set("recovery_wrapped_nonce", wrapped_rec->nonce_b64);
  body.Set("expected_key_version", 0);

  std::optional<std::string> payload = base::WriteJson(body);
  if (!payload) {
    std::move(done).Run(false, "", "请求序列化失败");
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(kVaultKeyringUrl);
  req->method = "PUT";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader("Authorization", "Bearer " + bearer_token);

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kVaultTrafficAnnotation);
  loader->AttachStringForUpload(*payload, "application/json");
  loader->SetAllowHttpErrorResults(true);
  auto* raw_loader = loader.get();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayTotpService::OnPutKeyringResponse,
                     weak_factory_.GetWeakPtr(), profile_weak, vault_key,
                     recovery_key, std::move(done), std::move(loader)),
      kMaxVaultResponseBytes);
}

void BrowseokayTotpService::OnPutKeyringResponse(
    base::WeakPtr<Profile> profile_weak,
    std::array<uint8_t, 32> vault_key,
    std::string recovery_key,
    base::OnceCallback<void(bool ok,
                            std::string recovery_key,
                            std::string error)> done,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  Profile* profile = profile_weak.get();
  const int status = HttpStatusCode(loader.get());
  if (!profile || status < 200 || status >= 300 || !response_body) {
    std::move(done).Run(false, "", ExtractServerError(response_body, status));
    return;
  }

  auto dict = base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state || !dict) {
    std::move(done).Run(false, "", "服务端返回格式异常");
    return;
  }

  state->vault_key = vault_key;
  state->has_remote_keyring = true;
  state->key_version = dict->FindInt("key_version").value_or(1);
  state->sync_error.clear();
  for (TotpEntry& e : state->entries) {
    if (!e.deleted) {
      e.dirty = true;
    }
  }
  SaveVault(profile);
  NotifyObservers(profile);
  SyncNow(profile, base::DoNothing());
  std::move(done).Run(true, std::move(recovery_key), "");
}

void BrowseokayTotpService::UnlockCloudVault(
    Profile* profile,
    std::string secret_input,
    bool is_recovery,
    base::OnceCallback<void(bool ok, std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, "无效的配置文件");
    return;
  }
  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target,
      base::BindOnce(&BrowseokayTotpService::OnTokenForUnlockVault,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     std::move(secret_input), is_recovery, std::move(done)));
}

void BrowseokayTotpService::OnTokenForUnlockVault(
    base::WeakPtr<Profile> profile_weak,
    std::string secret_input,
    bool is_recovery,
    base::OnceCallback<void(bool ok, std::string error)> done,
    std::string bearer_token) {
  Profile* profile = profile_weak.get();
  auto factory = UrlLoaderFactoryFor(profile);
  if (!profile || !factory) {
    std::move(done).Run(false, "网络服务不可用");
    return;
  }
  if (bearer_token.empty()) {
    std::move(done).Run(false, "请先登录 Browseokay 账号");
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(kVaultKeyringUrl);
  req->method = "GET";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader("Authorization", "Bearer " + bearer_token);

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kVaultTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  auto* raw_loader = loader.get();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayTotpService::OnGetKeyringResponse,
                     weak_factory_.GetWeakPtr(), profile_weak,
                     std::move(secret_input), is_recovery, std::move(done),
                     std::move(loader)),
      kMaxVaultResponseBytes);
}

void BrowseokayTotpService::OnGetKeyringResponse(
    base::WeakPtr<Profile> profile_weak,
    std::string secret_input,
    bool is_recovery,
    base::OnceCallback<void(bool ok, std::string error)> done,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  Profile* profile = profile_weak.get();
  const int status = HttpStatusCode(loader.get());
  if (!profile || status < 200 || status >= 300 || !response_body) {
    std::move(done).Run(false, ExtractServerError(response_body, status));
    return;
  }

  auto dict = base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  if (!dict) {
    std::move(done).Run(false, "服务端密钥环数据格式异常");
    return;
  }

  const std::string* salt_b64 = dict->FindString("kdf_salt");
  const int iterations =
      dict->FindInt("kdf_iterations").value_or(kDefaultPbkdf2Iterations);
  const std::string* wrapped =
      dict->FindString(is_recovery ? "recovery_wrapped_key"
                                   : "wrapped_vault_key");
  const std::string* nonce =
      dict->FindString(is_recovery ? "recovery_wrapped_nonce"
                                   : "wrapped_vault_key_nonce");
  if (!salt_b64 || !wrapped || !nonce) {
    std::move(done).Run(false, "云端密钥环缺少必要字段");
    return;
  }

  auto salt = base::Base64Decode(*salt_b64);
  if (!salt || salt->empty()) {
    std::move(done).Run(false, "KDF Salt 解码失败");
    return;
  }

  const std::string normalized =
      is_recovery ? NormalizeRecoveryKey(secret_input) : secret_input;
  const auto wrap_key = DeriveKeyPbkdf2Sha256(normalized, *salt, iterations);
  const std::string aad =
      is_recovery ? "browseokay-vault-recovery-v1"
                  : "browseokay-vault-keyring-v1";
  auto vk_b64 = Aes256GcmDecrypt(wrap_key, *nonce, *wrapped, aad);
  if (!vk_b64) {
    std::move(done).Run(false,
                        is_recovery ? "恢复密钥无效或解包失败"
                                    : "保险库密码错误");
    return;
  }
  auto vk_bytes = base::Base64Decode(*vk_b64);
  if (!vk_bytes || vk_bytes->size() != 32) {
    std::move(done).Run(false, "解包后的主密钥长度无效");
    return;
  }

  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state) {
    std::move(done).Run(false, "无法获取本地密钥库状态");
    return;
  }
  std::array<uint8_t, 32> key_arr{};
  std::copy(vk_bytes->begin(), vk_bytes->end(), key_arr.begin());
  state->vault_key = key_arr;
  state->has_remote_keyring = true;
  state->key_version = dict->FindInt("key_version").value_or(1);
  state->sync_error.clear();
  SaveVault(profile);
  NotifyObservers(profile);
  SyncNow(profile, std::move(done));
}

void BrowseokayTotpService::SyncNow(
    Profile* profile,
    base::OnceCallback<void(bool ok, std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  ProfileVaultState* state = GetOrCreateState(target);
  if (!target || !state) {
    if (done) {
      std::move(done).Run(false, "无效的配置文件");
    }
    return;
  }
  if (!state->vault_key) {
    if (done) {
      std::move(done).Run(false, "请先设置或解锁云端 2FA 保险库");
    }
    return;
  }
  if (state->sync_in_progress) {
    if (done) {
      std::move(done).Run(true, "");
    }
    return;
  }

  state->sync_in_progress = true;
  NotifyObservers(target);
  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target,
      base::BindOnce(&BrowseokayTotpService::OnTokenForSync,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     std::move(done)));
}

void BrowseokayTotpService::OnTokenForSync(
    base::WeakPtr<Profile> profile_weak,
    base::OnceCallback<void(bool ok, std::string error)> done,
    std::string bearer_token) {
  Profile* profile = profile_weak.get();
  ProfileVaultState* state = GetOrCreateState(profile);
  auto factory = UrlLoaderFactoryFor(profile);
  if (!profile || !state || !factory || bearer_token.empty()) {
    if (state) {
      state->sync_in_progress = false;
      state->sync_error = bearer_token.empty() ? "需要登录 Browseokay 账号"
                                               : "网络服务不可用";
      NotifyObservers(profile);
    }
    if (done) {
      std::move(done).Run(false, state ? state->sync_error : "同步失败");
    }
    return;
  }

  std::string url = std::string(kVaultTotpBaseUrl) + "?since_version=" +
                    base::NumberToString(state->last_sync_version) +
                    "&include_deleted=true";
  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(url);
  req->method = "GET";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader("Authorization", "Bearer " + bearer_token);

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kVaultTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  auto* raw_loader = loader.get();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayTotpService::OnListTotpResponse,
                     weak_factory_.GetWeakPtr(), profile_weak,
                     std::move(bearer_token), std::move(done),
                     std::move(loader)),
      kMaxVaultResponseBytes);
}

void BrowseokayTotpService::OnListTotpResponse(
    base::WeakPtr<Profile> profile_weak,
    std::string bearer_token,
    base::OnceCallback<void(bool ok, std::string error)> done,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  Profile* profile = profile_weak.get();
  ProfileVaultState* state = GetOrCreateState(profile);
  const int status = HttpStatusCode(loader.get());
  if (!profile || !state) {
    return;
  }
  if (status < 200 || status >= 300 || !response_body) {
    state->sync_in_progress = false;
    state->sync_error = ExtractServerError(response_body, status);
    NotifyObservers(profile);
    if (done) {
      std::move(done).Run(false, state->sync_error);
    }
    return;
  }

  auto root = base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  if (!root || !state->vault_key) {
    state->sync_in_progress = false;
    state->sync_error = "云端同步响应格式错误";
    NotifyObservers(profile);
    if (done) {
      std::move(done).Run(false, state->sync_error);
    }
    return;
  }

  if (auto hk = root->FindBool("has_keyring")) {
    state->has_remote_keyring = *hk;
  }
  if (auto lv = root->FindDouble("latest_version")) {
    state->last_sync_version =
        std::max(state->last_sync_version, static_cast<int64_t>(*lv));
  }

  if (const base::ListValue* items = root->FindList("items")) {
    for (const base::Value& v : *items) {
      if (!v.is_dict()) {
        continue;
      }
      const base::DictValue& d = v.GetDict();
      const std::string* id = d.FindString("id");
      if (!id || id->empty()) {
        continue;
      }
      const int64_t version =
          static_cast<int64_t>(d.FindDouble("version").value_or(0));
      const bool deleted = d.FindBool("deleted").value_or(false);

      auto existing_it = std::ranges::find_if(
          state->entries, [&](const TotpEntry& e) { return e.id == *id; });

      if (deleted) {
        if (existing_it != state->entries.end()) {
          state->entries.erase(existing_it);
        }
        continue;
      }

      const std::string* ciphertext = d.FindString("ciphertext");
      const std::string* nonce = d.FindString("nonce");
      if (!ciphertext || !nonce) {
        continue;
      }
      auto plain =
          Aes256GcmDecrypt(*state->vault_key, *nonce, *ciphertext, *id);
      if (!plain) {
        continue;
      }
      auto entry_dict = base::JSONReader::ReadDict(*plain, base::JSON_PARSE_RFC);
      if (!entry_dict) {
        continue;
      }
      auto parsed = EntryFromJsonDict(*entry_dict, *id);
      if (!parsed) {
        continue;
      }
      parsed->cloud_version = version;
      parsed->dirty = false;
      parsed->deleted = false;

      if (existing_it != state->entries.end()) {
        if (!existing_it->dirty || version >= existing_it->cloud_version) {
          *existing_it = std::move(*parsed);
        }
      } else {
        state->entries.push_back(std::move(*parsed));
      }
    }
  }

  SaveVault(profile);
  PushNextDirtyEntry(profile_weak, std::move(bearer_token), std::move(done));
}

void BrowseokayTotpService::PushNextDirtyEntry(
    base::WeakPtr<Profile> profile_weak,
    std::string bearer_token,
    base::OnceCallback<void(bool ok, std::string error)> done) {
  Profile* profile = profile_weak.get();
  ProfileVaultState* state = GetOrCreateState(profile);
  auto factory = UrlLoaderFactoryFor(profile);
  if (!profile || !state || !factory || !state->vault_key) {
    if (state) {
      state->sync_in_progress = false;
      NotifyObservers(profile);
    }
    if (done) {
      std::move(done).Run(false, "同步中断");
    }
    return;
  }

  auto it = std::ranges::find_if(state->entries,
                                 [](const TotpEntry& e) { return e.dirty; });
  if (it == state->entries.end()) {
    state->sync_in_progress = false;
    state->sync_error.clear();
    SaveVault(profile);
    NotifyObservers(profile);
    if (done) {
      std::move(done).Run(true, "");
    }
    return;
  }

  const std::string entry_id = it->id;
  const std::string item_url = std::string(kVaultTotpBaseUrl) + "/" + entry_id;
  auto req = std::make_unique<network::ResourceRequest>();
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader("Authorization", "Bearer " + bearer_token);

  if (it->deleted) {
    std::string del_url = item_url;
    if (it->cloud_version > 0) {
      del_url +=
          "?expected_version=" + base::NumberToString(it->cloud_version);
    }
    req->url = GURL(del_url);
    req->method = "DELETE";
    auto loader = network::SimpleURLLoader::Create(std::move(req),
                                                   kVaultTrafficAnnotation);
    loader->SetAllowHttpErrorResults(true);
    auto* raw_loader = loader.get();
    raw_loader->DownloadToString(
        factory.get(),
        base::BindOnce(&BrowseokayTotpService::OnPushEntryResponse,
                       weak_factory_.GetWeakPtr(), profile_weak, entry_id,
                       /*was_delete=*/true, std::move(bearer_token),
                       std::move(done), std::move(loader)),
        kMaxVaultResponseBytes);
    return;
  }

  std::optional<std::string> entry_json =
      base::WriteJson(EntryToJsonDict(*it, /*include_sync_fields=*/false));
  if (!entry_json) {
    it->dirty = false;
    PushNextDirtyEntry(profile_weak, std::move(bearer_token), std::move(done));
    return;
  }
  auto encrypted = Aes256GcmEncrypt(*state->vault_key, *entry_json, entry_id);
  if (!encrypted) {
    state->sync_in_progress = false;
    state->sync_error = "本地条目加密失败";
    NotifyObservers(profile);
    if (done) {
      std::move(done).Run(false, state->sync_error);
    }
    return;
  }

  base::DictValue body;
  body.Set("id", entry_id);
  body.Set("key_version", std::max(1, state->key_version));
  body.Set("ciphertext", encrypted->ciphertext_b64);
  body.Set("nonce", encrypted->nonce_b64);
  body.Set("expected_version", static_cast<double>(it->cloud_version));
  std::optional<std::string> body_json = base::WriteJson(body);
  if (!body_json) {
    state->sync_in_progress = false;
    NotifyObservers(profile);
    if (done) {
      std::move(done).Run(false, "序列化失败");
    }
    return;
  }

  req->url = GURL(item_url);
  req->method = "PUT";
  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kVaultTrafficAnnotation);
  loader->AttachStringForUpload(*body_json, "application/json");
  loader->SetAllowHttpErrorResults(true);
  auto* raw_loader = loader.get();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayTotpService::OnPushEntryResponse,
                     weak_factory_.GetWeakPtr(), profile_weak, entry_id,
                     /*was_delete=*/false, std::move(bearer_token),
                     std::move(done), std::move(loader)),
      kMaxVaultResponseBytes);
}

void BrowseokayTotpService::OnPushEntryResponse(
    base::WeakPtr<Profile> profile_weak,
    std::string entry_id,
    bool was_delete,
    std::string bearer_token,
    base::OnceCallback<void(bool ok, std::string error)> done,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  Profile* profile = profile_weak.get();
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!profile || !state) {
    return;
  }
  const int status = HttpStatusCode(loader.get());
  if ((status < 200 || status >= 300) && !(was_delete && status == 404)) {
    state->sync_in_progress = false;
    state->sync_error = ExtractServerError(response_body, status);
    NotifyObservers(profile);
    if (done) {
      std::move(done).Run(false, state->sync_error);
    }
    return;
  }

  if (was_delete) {
    std::erase_if(state->entries,
                  [&](const TotpEntry& e) { return e.id == entry_id; });
  } else {
    int64_t new_ver = 0;
    if (response_body) {
      if (auto dict =
              base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC)) {
        if (const base::DictValue* item = dict->FindDict("item")) {
          new_ver = static_cast<int64_t>(
              item->FindDouble("version").value_or(0));
        }
      }
    }
    for (TotpEntry& e : state->entries) {
      if (e.id == entry_id) {
        e.dirty = false;
        if (new_ver > 0) {
          e.cloud_version = new_ver;
          state->last_sync_version =
              std::max(state->last_sync_version, new_ver);
        }
        break;
      }
    }
  }

  PushNextDirtyEntry(profile_weak, std::move(bearer_token), std::move(done));
}

void BrowseokayTotpService::OnRemoteVaultEvent(Profile* profile,
                                                 int64_t vault_version,
                                                 bool vault_reset) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  if (vault_reset) {
    if (ProfileVaultState* state = GetOrCreateState(target)) {
      state->vault_key.reset();
      state->has_remote_keyring = false;
      state->key_version = 0;
      state->last_sync_version = 0;
      state->sync_error.clear();
      for (TotpEntry& e : state->entries) {
        e.cloud_version = 0;
      }
      SaveVault(target);
      NotifyObservers(target);
    }
    return;
  }
  if (vault_version > 0) {
    EnsureLoaded(target,
                 base::BindOnce(
                     [](base::WeakPtr<BrowseokayTotpService> self,
                        base::WeakPtr<Profile> p_weak, int64_t ver) {
                       Profile* p = p_weak.get();
                       if (!self || !p) {
                         return;
                       }
                       ProfileVaultState* st = self->FindState(p)
                                                   ? self->GetOrCreateState(p)
                                                   : nullptr;
                       if (st && st->vault_key &&
                           ver > st->last_sync_version) {
                         self->SyncNow(p, base::DoNothing());
                       }
                     },
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     vault_version));
  }
}

void BrowseokayTotpService::OnProfileWillBeDestroyed(Profile* profile) {
  auto it = states_.find(profile);
  if (it != states_.end()) {
    profile->RemoveObserver(this);
    states_.erase(it);
  }
}

void BrowseokayTotpService::NotifyObservers(Profile* profile) {
  for (Observer& obs : observers_) {
    obs.OnTotpVaultChanged(profile);
  }
}

}  // namespace browseokay::totp
