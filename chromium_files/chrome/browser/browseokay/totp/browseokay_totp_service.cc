// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"

#include <algorithm>
#include <limits>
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
#include "chrome/browser/browseokay/totp/totp_autofill_helper.h"
#include "chrome/browser/profiles/profile.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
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
constexpr char kVaultAutoKeyUrl[] =
    "https://api.browseokay.okayok.ai/v1/vault/auto-key";
constexpr char kVaultTotpBaseUrl[] =
    "https://api.browseokay.okayok.ai/v1/vault/totp";
constexpr size_t kMaxVaultResponseBytes = 2 * 1024 * 1024;
constexpr int64_t kDayMs = 24LL * 3600 * 1000;
constexpr int64_t kTrashRetentionMs = 30LL * kDayMs;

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

const TotpEntry* FindDomainMatchedEntry(const std::vector<TotpEntry>& entries,
                                        const GURL& url,
                                        std::string_view account_hint,
                                        std::string* out_error) {
  std::string hint_lower = base::ToLowerASCII(
      base::TrimWhitespaceASCII(account_hint, base::TRIM_ALL));
  for (const TotpEntry& e : entries) {
    if (e.deleted) {
      continue;
    }
    bool domain_hit = false;
    for (const std::string& d : e.domains) {
      if (DomainMatchesUrl(d, url)) {
        domain_hit = true;
        break;
      }
    }
    if (!domain_hit) {
      continue;
    }
    if (hint_lower.empty()) {
      return &e;
    }
    std::string acct_lower = base::ToLowerASCII(e.account);
    std::string issuer_lower = base::ToLowerASCII(e.issuer);
    if (acct_lower.find(hint_lower) != std::string::npos ||
        issuer_lower.find(hint_lower) != std::string::npos) {
      return &e;
    }
  }
  if (out_error) {
    *out_error = hint_lower.empty() ? "当前域名未绑定 2FA 账号"
                                    : "未在当前域名找到匹配指定账号的 2FA 条目";
  }
  return nullptr;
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

QrImportCandidate::QrImportCandidate() = default;
QrImportCandidate::QrImportCandidate(const QrImportCandidate&) = default;
QrImportCandidate::QrImportCandidate(QrImportCandidate&&) = default;
QrImportCandidate& QrImportCandidate::operator=(const QrImportCandidate&) = default;
QrImportCandidate& QrImportCandidate::operator=(QrImportCandidate&&) = default;
QrImportCandidate::~QrImportCandidate() = default;

AgentFillResult::AgentFillResult() = default;
AgentFillResult::AgentFillResult(const AgentFillResult&) = default;
AgentFillResult::AgentFillResult(AgentFillResult&&) = default;
AgentFillResult& AgentFillResult::operator=(const AgentFillResult&) = default;
AgentFillResult& AgentFillResult::operator=(AgentFillResult&&) = default;
AgentFillResult::~AgentFillResult() = default;

AgentCodeResult::AgentCodeResult() = default;
AgentCodeResult::AgentCodeResult(const AgentCodeResult&) = default;
AgentCodeResult::AgentCodeResult(AgentCodeResult&&) = default;
AgentCodeResult& AgentCodeResult::operator=(const AgentCodeResult&) = default;
AgentCodeResult& AgentCodeResult::operator=(AgentCodeResult&&) = default;
AgentCodeResult::~AgentCodeResult() = default;

TotpDeletedItem::TotpDeletedItem() = default;
TotpDeletedItem::TotpDeletedItem(const TotpDeletedItem&) = default;
TotpDeletedItem::TotpDeletedItem(TotpDeletedItem&&) = default;
TotpDeletedItem& TotpDeletedItem::operator=(const TotpDeletedItem&) = default;
TotpDeletedItem& TotpDeletedItem::operator=(TotpDeletedItem&&) = default;
TotpDeletedItem::~TotpDeletedItem() = default;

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
    TriggerInitialAutoSyncIfNeeded(state->profile);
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

  const int64_t now_ms = NowMillis();
  const size_t pruned = std::erase_if(state->entries, [&](const TotpEntry& e) {
    return e.deleted && !e.dirty &&
           (e.updated_at_ms <= 0 || now_ms - e.updated_at_ms >= kTrashRetentionMs);
  });
  FinishLoad(state);
  if (pruned > 0) {
    SaveVault(profile);
  }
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
  TriggerInitialAutoSyncIfNeeded(state->profile);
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

namespace {

std::vector<TotpEntry> ParseAnyOtpUri(std::string_view uri) {
  std::string_view trimmed = base::TrimWhitespaceASCII(uri, base::TRIM_ALL);
  if (base::StartsWith(trimmed, "otpauth-migration://",
                       base::CompareCase::INSENSITIVE_ASCII)) {
    return ParseOtpAuthMigrationUri(trimmed);
  }
  std::vector<TotpEntry> out;
  if (auto single = ParseOtpAuthUri(trimmed)) {
    out.push_back(std::move(*single));
  }
  return out;
}

bool SameAccountForReplace(const TotpEntry& existing,
                           const TotpEntry& candidate,
                           std::string_view domain_to_attach) {
  if (existing.deleted) {
    return false;
  }
  if (!candidate.account.empty()) {
    if (!base::EqualsCaseInsensitiveASCII(existing.account,
                                          candidate.account)) {
      return false;
    }
    if (!candidate.issuer.empty() && !existing.issuer.empty() &&
        base::EqualsCaseInsensitiveASCII(existing.issuer, candidate.issuer)) {
      return true;
    }
    return !domain_to_attach.empty() &&
           std::ranges::contains(existing.domains, domain_to_attach);
  }
  return !candidate.issuer.empty() && existing.account.empty() &&
         base::EqualsCaseInsensitiveASCII(existing.issuer, candidate.issuer) &&
         !domain_to_attach.empty() &&
         std::ranges::contains(existing.domains, domain_to_attach);
}

}  // namespace

void BrowseokayTotpService::AddFromUri(
    Profile* profile,
    std::string_view uri,
    std::string_view context_host,
    base::OnceCallback<void(int added_count, std::string summary_or_error)>
        done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::vector<TotpEntry> parsed = ParseAnyOtpUri(uri);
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
                     std::move(host_copy), /*replace_existing=*/true,
                     base::BindOnce(
                         [](base::OnceCallback<void(int, std::string)> cb,
                            bool /*ok*/, std::string /*entry_id*/,
                            std::string msg, int changed_count) {
                           std::move(cb).Run(changed_count, std::move(msg));
                         },
                         std::move(done))));
}

std::optional<QrImportCandidate> BrowseokayTotpService::InspectQrUriForImport(
    Profile* profile,
    std::string_view uri,
    std::string_view context_host) const {
  std::vector<TotpEntry> parsed = ParseAnyOtpUri(uri);
  if (parsed.empty()) {
    return std::nullopt;
  }
  const TotpEntry& candidate = parsed[0];
  QrImportCandidate out;
  out.raw_uri = std::string(base::TrimWhitespaceASCII(uri, base::TRIM_ALL));
  out.issuer = candidate.issuer;
  out.account = candidate.account;
  out.domain = DomainKeyForHost(context_host);
  if (auto res = ComputeTotp(candidate, NowSeconds())) {
    out.preview_code = std::move(res->code);
    out.remaining_seconds = res->remaining_seconds;
  }

  const ProfileVaultState* state = FindState(profile);
  if (state) {
    auto exact_it = std::ranges::find_if(
        state->entries, [&](const TotpEntry& existing) {
          return !existing.deleted &&
                 existing.secret_base32 == candidate.secret_base32;
        });
    if (exact_it != state->entries.end()) {
      out.is_exact_duplicate = true;
      out.domain_already_bound =
          out.domain.empty() ||
          std::ranges::contains(exact_it->domains, out.domain);
      out.existing_entry_id = exact_it->id;
      return out;
    }
    auto replace_it = std::ranges::find_if(
        state->entries, [&](const TotpEntry& existing) {
          return SameAccountForReplace(existing, candidate, out.domain);
        });
    if (replace_it != state->entries.end()) {
      out.is_update_existing = true;
      out.existing_entry_id = replace_it->id;
    }
  }
  return out;
}

void BrowseokayTotpService::SaveOrUpdateFromUri(
    Profile* profile,
    std::string_view uri,
    std::string_view context_host,
    bool replace_existing,
    base::OnceCallback<void(bool ok,
                            std::string entry_id,
                            std::string summary_or_error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::vector<TotpEntry> parsed = ParseAnyOtpUri(uri);
  if (parsed.empty()) {
    std::move(done).Run(false, "", "未识别到有效的 2FA（otpauth://）密钥内容");
    return;
  }
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, "", "无效的浏览器配置文件");
    return;
  }
  std::string host_copy(context_host);
  EnsureLoaded(
      target,
      base::BindOnce(&BrowseokayTotpService::AddParsedEntries,
                     weak_factory_.GetWeakPtr(), target, std::move(parsed),
                     std::move(host_copy), replace_existing,
                     base::BindOnce(
                         [](base::OnceCallback<void(bool, std::string,
                                                    std::string)> cb,
                            bool ok, std::string entry_id, std::string msg,
                            int /*added_count*/) {
                           std::move(cb).Run(ok, std::move(entry_id),
                                             std::move(msg));
                         },
                         std::move(done))));
}

void BrowseokayTotpService::AddParsedEntries(
    Profile* profile,
    std::vector<TotpEntry> parsed,
    std::string_view context_host,
    bool replace_existing,
    base::OnceCallback<void(bool ok,
                            std::string entry_id,
                            std::string summary_or_error,
                            int added_count)> done) {
  ProfileVaultState* state = GetOrCreateState(profile);
  if (!state) {
    std::move(done).Run(false, "", "无法初始化本地密钥库", 0);
    return;
  }

  const std::string domain_to_attach = DomainKeyForHost(context_host);
  int added = 0;
  int updated = 0;
  bool any_domain_attached = false;
  std::string primary_entry_id;
  std::vector<std::string> labels;
  const int64_t now = NowMillis();

  for (TotpEntry& candidate : parsed) {
    if (!domain_to_attach.empty()) {
      candidate.domains.push_back(domain_to_attach);
    }
    auto exact_it = std::ranges::find_if(
        state->entries, [&](const TotpEntry& existing) {
          return !existing.deleted &&
                 existing.secret_base32 == candidate.secret_base32;
        });
    if (exact_it != state->entries.end()) {
      if (primary_entry_id.empty()) {
        primary_entry_id = exact_it->id;
      }
      if (!domain_to_attach.empty() &&
          !std::ranges::contains(exact_it->domains, domain_to_attach)) {
        exact_it->domains.push_back(domain_to_attach);
        exact_it->updated_at_ms = now;
        exact_it->dirty = true;
        any_domain_attached = true;
      }
      continue;
    }

    if (replace_existing) {
      auto replace_it = std::ranges::find_if(
          state->entries, [&](const TotpEntry& existing) {
            return SameAccountForReplace(existing, candidate, domain_to_attach);
          });
      if (replace_it != state->entries.end()) {
        if (candidate.issuer.empty() && !replace_it->issuer.empty()) {
          candidate.issuer = replace_it->issuer;
        }
        for (const std::string& old_dom : replace_it->domains) {
          if (!old_dom.empty() &&
              !std::ranges::contains(candidate.domains, old_dom)) {
            candidate.domains.push_back(old_dom);
          }
        }
        // Archive the replaced entry to Trash instead of overwriting in-place
        // so the user can recover the old secret if website setup aborts.
        replace_it->deleted = true;
        replace_it->dirty = true;
        replace_it->updated_at_ms = now;

        candidate.id = GenerateRandomId();
        candidate.created_at_ms = now;
        candidate.updated_at_ms = now;
        candidate.dirty = true;
        candidate.deleted = false;
        if (primary_entry_id.empty()) {
          primary_entry_id = candidate.id;
        }
        labels.push_back(candidate.issuer.empty()
                             ? candidate.account
                             : (candidate.issuer + " (" + candidate.account +
                                ")"));
        state->entries.push_back(std::move(candidate));
        ++updated;
        continue;
      }
    }

    candidate.id = GenerateRandomId();
    candidate.created_at_ms = now;
    candidate.updated_at_ms = now;
    candidate.dirty = true;
    candidate.deleted = false;
    if (primary_entry_id.empty()) {
      primary_entry_id = candidate.id;
    }
    labels.push_back(candidate.issuer.empty()
                         ? candidate.account
                         : (candidate.issuer + " (" + candidate.account + ")"));
    state->entries.push_back(std::move(candidate));
    ++added;
  }

  SaveVault(profile);
  NotifyObservers(profile);
  if (IsCloudSyncEnabled(profile) &&
      (added > 0 || updated > 0 || any_domain_attached)) {
    SyncNow(profile, base::DoNothing());
  }

  if (added == 0 && updated == 0) {
    std::move(done).Run(
        true, primary_entry_id,
        any_domain_attached ? "该 2FA 账号已存在，已自动补充当前域名绑定"
                            : "该 2FA 账号已在验证器中",
        0);
    return;
  }
  if (added == 0 && updated > 0) {
    std::string summary =
        "已更新 " + base::NumberToString(updated) +
        " 个 2FA 账号密钥（原密钥已移入回收站保留 30 天）：" +
        base::JoinString(labels, "、");
    std::move(done).Run(true, primary_entry_id, std::move(summary), updated);
    return;
  }
  if (added > 0 && updated > 0) {
    std::string summary =
        "已保存 " + base::NumberToString(added) + " 个并更新 " +
        base::NumberToString(updated) +
        " 个 2FA 账号（原密钥已移入回收站）：" +
        base::JoinString(labels, "、");
    std::move(done).Run(true, primary_entry_id, std::move(summary),
                        added + updated);
    return;
  }
  std::string summary = "已保存 " + base::NumberToString(added) +
                        " 个 2FA 账号：" + base::JoinString(labels, "、");
  std::move(done).Run(true, primary_entry_id, std::move(summary), added);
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
                     std::string(), /*replace_existing=*/true,
                     base::BindOnce(
                         [](base::OnceCallback<void(bool, std::string)> cb,
                            bool /*ok*/, std::string /*entry_id*/,
                            std::string msg, int changed_count) {
                           std::move(cb).Run(changed_count > 0, std::move(msg));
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
              if (it->id == target_id && !it->deleted) {
                found = true;
                it->deleted = true;
                it->dirty = true;
                it->updated_at_ms = NowMillis();
                break;
              }
            }
            if (found) {
              self->SaveVault(p);
              self->NotifyObservers(p);
              if (self->IsCloudSyncEnabled(p)) {
                self->SyncNow(p, base::DoNothing());
              }
            }
            std::move(cb).Run(found);
          },
          weak_factory_.GetWeakPtr(), target->GetWeakPtr(), std::move(id),
          std::move(done)));
}

void BrowseokayTotpService::RestoreEntry(
    Profile* profile,
    std::string id,
    base::OnceCallback<void(bool ok)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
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
            bool restored = false;
            const int64_t now = NowMillis();
            for (TotpEntry& e : state->entries) {
              if (e.id == target_id && e.deleted && e.updated_at_ms > 0) {
                e.deleted = false;
                e.dirty = true;
                e.updated_at_ms = now;
                if (e.cloud_version == 0) {
                  e.id = GenerateRandomId();
                }
                restored = true;
                break;
              }
            }
            if (restored) {
              self->SaveVault(p);
              self->NotifyObservers(p);
              if (self->IsCloudSyncEnabled(p)) {
                self->SyncNow(p, base::DoNothing());
              }
            }
            std::move(cb).Run(restored);
          },
          weak_factory_.GetWeakPtr(), target->GetWeakPtr(), std::move(id),
          std::move(done)));
}

void BrowseokayTotpService::PurgeDeletedEntryWithAuth(
    Profile* profile,
    std::string id,
    base::OnceCallback<void(bool ok, std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, "无效的浏览器配置文件");
    return;
  }
  auto run_purge = base::BindOnce(
      [](base::WeakPtr<BrowseokayTotpService> self,
         base::WeakPtr<Profile> p_weak, std::string entry_id,
         base::OnceCallback<void(bool, std::string)> cb, bool authorized,
         std::string err) {
        Profile* p = p_weak.get();
        if (!self || !p) {
          std::move(cb).Run(false, "配置文件不可用");
          return;
        }
        if (!authorized) {
          std::move(cb).Run(false, err.empty() ? "已取消身份验证" : err);
          return;
        }
        self->EnsureLoaded(
            p,
            base::BindOnce(
                [](base::WeakPtr<BrowseokayTotpService> s2,
                   base::WeakPtr<Profile> p2_weak, std::string target_id,
                   base::OnceCallback<void(bool, std::string)> inner_cb) {
                  Profile* p2 = p2_weak.get();
                  if (!s2 || !p2) {
                    std::move(inner_cb).Run(false, "配置文件不可用");
                    return;
                  }
                  ProfileVaultState* state = s2->GetOrCreateState(p2);
                  if (!state) {
                    std::move(inner_cb).Run(false, "密钥库未就绪");
                    return;
                  }
                  bool found = false;
                  bool need_sync = false;
                  for (auto it = state->entries.begin();
                       it != state->entries.end(); ++it) {
                    if (it->id == target_id && it->deleted) {
                      found = true;
                      if (it->cloud_version == 0 && !it->dirty) {
                        state->entries.erase(it);
                      } else {
                        it->deleted = true;
                        it->dirty = true;
                        it->updated_at_ms = 0;
                        need_sync = true;
                      }
                      break;
                    }
                  }
                  if (found) {
                    s2->SaveVault(p2);
                    s2->NotifyObservers(p2);
                    if (need_sync && s2->IsCloudSyncEnabled(p2)) {
                      s2->SyncNow(p2, base::DoNothing());
                    }
                  }
                  std::move(inner_cb).Run(
                      found, found ? std::string() : "未找到该 2FA 记录");
                },
                self, p->GetWeakPtr(), std::move(entry_id), std::move(cb)));
      },
      weak_factory_.GetWeakPtr(), target->GetWeakPtr(), std::move(id),
      std::move(done));

  const bool require_touch =
      target->GetPrefs() &&
      target->GetPrefs()->GetBoolean(kTotpRequireTouchIdPref);
#if BUILDFLAG(IS_MAC)
  if (require_touch) {
    AuthenticateWithTouchId("验证身份以永久删除 2FA 账号",
                            std::move(run_purge));
    return;
  }
#endif
  std::move(run_purge).Run(true, "");
}

void BrowseokayTotpService::PurgeAllDeletedEntriesWithAuth(
    Profile* profile,
    base::OnceCallback<void(bool ok, int purged_count, std::string error)>
        done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run(false, 0, "无效的浏览器配置文件");
    return;
  }
  auto run_purge_all = base::BindOnce(
      [](base::WeakPtr<BrowseokayTotpService> self,
         base::WeakPtr<Profile> p_weak,
         base::OnceCallback<void(bool, int, std::string)> cb, bool authorized,
         std::string err) {
        Profile* p = p_weak.get();
        if (!self || !p) {
          std::move(cb).Run(false, 0, "配置文件不可用");
          return;
        }
        if (!authorized) {
          std::move(cb).Run(false, 0, err.empty() ? "已取消身份验证" : err);
          return;
        }
        self->EnsureLoaded(
            p,
            base::BindOnce(
                [](base::WeakPtr<BrowseokayTotpService> s2,
                   base::WeakPtr<Profile> p2_weak,
                   base::OnceCallback<void(bool, int, std::string)> inner_cb) {
                  Profile* p2 = p2_weak.get();
                  if (!s2 || !p2) {
                    std::move(inner_cb).Run(false, 0, "配置文件不可用");
                    return;
                  }
                  ProfileVaultState* state = s2->GetOrCreateState(p2);
                  if (!state) {
                    std::move(inner_cb).Run(false, 0, "密钥库未就绪");
                    return;
                  }
                  int purged = 0;
                  bool need_sync = false;
                  for (auto it = state->entries.begin();
                       it != state->entries.end();) {
                    if (it->deleted && it->updated_at_ms > 0) {
                      ++purged;
                      if (it->cloud_version == 0 && !it->dirty) {
                        it = state->entries.erase(it);
                        continue;
                      }
                      it->deleted = true;
                      it->dirty = true;
                      it->updated_at_ms = 0;
                      need_sync = true;
                    }
                    ++it;
                  }
                  if (purged > 0) {
                    s2->SaveVault(p2);
                    s2->NotifyObservers(p2);
                    if (need_sync && s2->IsCloudSyncEnabled(p2)) {
                      s2->SyncNow(p2, base::DoNothing());
                    }
                  }
                  std::move(inner_cb).Run(true, purged, "");
                },
                self, p->GetWeakPtr(), std::move(cb)));
      },
      weak_factory_.GetWeakPtr(), target->GetWeakPtr(), std::move(done));

  const bool require_touch =
      target->GetPrefs() &&
      target->GetPrefs()->GetBoolean(kTotpRequireTouchIdPref);
#if BUILDFLAG(IS_MAC)
  if (require_touch) {
    AuthenticateWithTouchId("验证身份以清空 2FA 回收站",
                            std::move(run_purge_all));
    return;
  }
#endif
  std::move(run_purge_all).Run(true, "");
}

std::vector<TotpDeletedItem> BrowseokayTotpService::GetDeletedEntriesSnapshot(
    Profile* profile) const {
  std::vector<TotpDeletedItem> out;
  const ProfileVaultState* state = FindState(profile);
  if (!state) {
    return out;
  }
  const int64_t now_ms = NowMillis();
  for (const TotpEntry& e : state->entries) {
    if (!e.deleted || e.updated_at_ms <= 0 ||
        now_ms - e.updated_at_ms >= kTrashRetentionMs) {
      continue;
    }
    TotpDeletedItem item;
    item.id = e.id;
    item.issuer = e.issuer;
    item.account = e.account;
    item.domains = e.domains;
    item.deleted_at_ms = e.updated_at_ms;
    const int64_t age_ms = std::max<int64_t>(0, now_ms - e.updated_at_ms);
    const int64_t remain_ms = kTrashRetentionMs - age_ms;
    item.days_remaining =
        std::clamp<int>(static_cast<int>((remain_ms + kDayMs - 1) / kDayMs), 1, 30);
    out.push_back(std::move(item));
  }
  std::sort(out.begin(), out.end(),
            [](const TotpDeletedItem& a, const TotpDeletedItem& b) {
              return a.deleted_at_ms > b.deleted_at_ms;
            });
  return out;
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
  snap.cloud_sync_enabled = IsCloudSyncEnabled(target);
  snap.allow_agent_autofill = IsAgentAutofillAllowed(target);
  snap.allow_agent_read_code = IsAgentReadCodeAllowed(target);
  if (const ProfileVaultState* state = FindState(target)) {
    snap.unlocked = state->vault_key.has_value();
    snap.has_remote_keyring = state->has_remote_keyring || state->key_version > 0;
    snap.sync_in_progress =
        state->sync_in_progress || state->auto_key_in_progress;
    snap.key_version = state->key_version;
    snap.last_sync_version = state->last_sync_version;
    snap.sync_error = state->sync_error;
  }
  return snap;
}

bool BrowseokayTotpService::IsCloudSyncEnabled(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !target->GetPrefs()) {
    return true;
  }
  return target->GetPrefs()->GetBoolean(browseokay::kTotpCloudSyncEnabledPref);
}

void BrowseokayTotpService::SetCloudSyncEnabled(Profile* profile,
                                                bool enabled) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  if (target->GetPrefs()) {
    target->GetPrefs()->SetBoolean(browseokay::kTotpCloudSyncEnabledPref,
                                    enabled);
  }
  if (ProfileVaultState* state = GetOrCreateState(target)) {
    if (!enabled) {
      state->sync_error.clear();
    } else {
      state->initial_sync_done = false;
    }
  }
  NotifyObservers(target);
  if (enabled) {
    EnsureAutoSyncReady(target, base::DoNothing());
  }
}

bool BrowseokayTotpService::IsAgentAutofillAllowed(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !target->GetPrefs()) {
    return true;
  }
  return target->GetPrefs()->GetBoolean(browseokay::kTotpAllowAgentAutofillPref);
}

void BrowseokayTotpService::SetAgentAutofillAllowed(Profile* profile,
                                                   bool allowed) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  if (target->GetPrefs()) {
    target->GetPrefs()->SetBoolean(browseokay::kTotpAllowAgentAutofillPref,
                                    allowed);
  }
  NotifyObservers(target);
}

bool BrowseokayTotpService::IsAgentReadCodeAllowed(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !target->GetPrefs()) {
    return false;
  }
  return target->GetPrefs()->GetBoolean(browseokay::kTotpAllowAgentReadCodePref);
}

void BrowseokayTotpService::SetAgentReadCodeAllowed(Profile* profile,
                                                   bool allowed) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  if (target->GetPrefs()) {
    target->GetPrefs()->SetBoolean(browseokay::kTotpAllowAgentReadCodePref,
                                    allowed);
  }
  NotifyObservers(target);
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
  ComputeFreshCodeWithGuard(target->GetWeakPtr(), std::move(entry_id),
                            std::move(done), true, "");
}

void BrowseokayTotpService::GenerateFreshCodeNoAuth(
    Profile* profile,
    std::string entry_id,
    base::OnceCallback<void(std::string code, std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    std::move(done).Run("", "无效的配置文件");
    return;
  }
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

void BrowseokayTotpService::FillCodeForAgent(
    Profile* profile,
    base::WeakPtr<content::WebContents> web_contents,
    std::string account_hint,
    base::OnceCallback<void(AgentFillResult)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    AgentFillResult out;
    out.error = "无效的配置文件";
    std::move(done).Run(std::move(out));
    return;
  }
  if (!IsAgentAutofillAllowed(target)) {
    AgentFillResult out;
    out.error = "已关闭 AI Agent 自动填入 2FA 权限，请在设置中开启";
    std::move(done).Run(std::move(out));
    return;
  }
  EnsureLoaded(
      target,
      base::BindOnce(&BrowseokayTotpService::ComputeFreshCodeForAgent,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     web_contents, std::move(account_hint), std::move(done)));
}

void BrowseokayTotpService::ComputeFreshCodeForAgent(
    base::WeakPtr<Profile> profile_weak,
    base::WeakPtr<content::WebContents> web_contents,
    std::string account_hint,
    base::OnceCallback<void(AgentFillResult)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  AgentFillResult out;
  Profile* target = ResolveTargetProfile(profile_weak.get());
  if (!target || !web_contents) {
    out.error = "当前标签页不可用";
    std::move(done).Run(std::move(out));
    return;
  }
  if (!IsAgentAutofillAllowed(target)) {
    out.error = "已关闭 AI Agent 自动填入 2FA 权限，请在设置中开启";
    std::move(done).Run(std::move(out));
    return;
  }

  const GURL url = web_contents->GetLastCommittedURL();
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    out.error = "当前页面不是 HTTP/HTTPS 网页，拒绝自动填入 2FA";
    std::move(done).Run(std::move(out));
    return;
  }
  out.domain = DomainKeyForHost(url.host());
  if (out.domain.empty()) {
    out.domain = NormalizeDomain(url.host());
  }

  const ProfileVaultState* state = FindState(target);
  if (!state) {
    out.error = "2FA 验证器未就绪";
    std::move(done).Run(std::move(out));
    return;
  }

  const TotpEntry* matched =
      FindDomainMatchedEntry(state->entries, url, account_hint, &out.error);
  if (!matched) {
    std::move(done).Run(std::move(out));
    return;
  }

  auto res = ComputeTotp(*matched, NowSeconds());
  if (!res) {
    out.error = "无法生成 TOTP 验证码";
    std::move(done).Run(std::move(out));
    return;
  }
  if (res->remaining_seconds <= 2) {
    const int wait_secs = res->remaining_seconds + 1;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&BrowseokayTotpService::ComputeFreshCodeForAgent,
                       weak_factory_.GetWeakPtr(), profile_weak, web_contents,
                       std::move(account_hint), std::move(done)),
        base::Seconds(wait_secs));
    return;
  }

  out.issuer = matched->issuer;
  out.account = matched->account;
  content::RenderFrameHost* rfh = web_contents->GetFocusedFrame();
  if (!rfh || !rfh->IsRenderFrameLive()) {
    rfh = web_contents->GetPrimaryMainFrame();
  }
  if (!rfh || !rfh->IsRenderFrameLive()) {
    out.error = "当前页面渲染帧不可用";
    std::move(done).Run(std::move(out));
    return;
  }

  FillOtpInRenderFrameWithResult(
      rfh, res->code,
      base::BindOnce(
          [](AgentFillResult result, base::OnceCallback<void(AgentFillResult)> cb,
             bool filled, std::string kind) {
            result.filled = filled;
            result.input_kind = std::move(kind);
            if (filled) {
              result.ok = true;
            } else {
              result.ok = false;
              result.error = "当前页面未检测到可见的 2FA 验证码输入框";
            }
            std::move(cb).Run(std::move(result));
          },
          std::move(out), std::move(done)));
}

void BrowseokayTotpService::GetCodeForAgent(
    Profile* profile,
    base::WeakPtr<content::WebContents> web_contents,
    std::string account_hint,
    base::OnceCallback<void(AgentCodeResult)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    AgentCodeResult out;
    out.error = "无效的配置文件";
    std::move(done).Run(std::move(out));
    return;
  }
  if (!IsAgentReadCodeAllowed(target)) {
    AgentCodeResult out;
    out.error = "已关闭 AI Agent 读取 2FA 验证码权限，请在设置 → 2FA 验证器中开启";
    std::move(done).Run(std::move(out));
    return;
  }
  EnsureLoaded(
      target,
      base::BindOnce(&BrowseokayTotpService::ComputeCodeToReadForAgent,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     web_contents, std::move(account_hint), std::move(done)));
}

void BrowseokayTotpService::ComputeCodeToReadForAgent(
    base::WeakPtr<Profile> profile_weak,
    base::WeakPtr<content::WebContents> web_contents,
    std::string account_hint,
    base::OnceCallback<void(AgentCodeResult)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  AgentCodeResult out;
  Profile* target = ResolveTargetProfile(profile_weak.get());
  if (!target || !web_contents) {
    out.error = "当前标签页不可用";
    std::move(done).Run(std::move(out));
    return;
  }
  if (!IsAgentReadCodeAllowed(target)) {
    out.error = "已关闭 AI Agent 读取 2FA 验证码权限，请在设置 → 2FA 验证器中开启";
    std::move(done).Run(std::move(out));
    return;
  }

  const GURL url = web_contents->GetLastCommittedURL();
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    out.error = "当前页面不是 HTTP/HTTPS 网页，拒绝读取 2FA 验证码";
    std::move(done).Run(std::move(out));
    return;
  }
  out.domain = DomainKeyForHost(url.host());
  if (out.domain.empty()) {
    out.domain = NormalizeDomain(url.host());
  }

  const ProfileVaultState* state = FindState(target);
  if (!state) {
    out.error = "2FA 验证器未就绪";
    std::move(done).Run(std::move(out));
    return;
  }

  const TotpEntry* matched =
      FindDomainMatchedEntry(state->entries, url, account_hint, &out.error);
  if (!matched) {
    std::move(done).Run(std::move(out));
    return;
  }

  auto res = ComputeTotp(*matched, NowSeconds());
  if (!res) {
    out.error = "无法生成 TOTP 验证码";
    std::move(done).Run(std::move(out));
    return;
  }
  if (res->remaining_seconds <= 2) {
    const int wait_secs = res->remaining_seconds + 1;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&BrowseokayTotpService::ComputeCodeToReadForAgent,
                       weak_factory_.GetWeakPtr(), profile_weak, web_contents,
                       std::move(account_hint), std::move(done)),
        base::Seconds(wait_secs));
    return;
  }

  out.ok = true;
  out.code = std::move(res->code);
  out.remaining_seconds = res->remaining_seconds;
  out.issuer = matched->issuer;
  out.account = matched->account;
  std::move(done).Run(std::move(out));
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

void BrowseokayTotpService::EnsureAutoSyncReady(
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
  if (!IsCloudSyncEnabled(target)) {
    if (done) {
      std::move(done).Run(false, "云端加密同步已关闭");
    }
    return;
  }
  if (state->vault_key) {
    if (done) {
      std::move(done).Run(true, "");
    }
    return;
  }
  if (done) {
    state->pending_auto_key_callbacks.push_back(std::move(done));
  }
  if (state->auto_key_in_progress) {
    return;
  }
  state->auto_key_in_progress = true;
  NotifyObservers(target);
  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target,
      base::BindOnce(&BrowseokayTotpService::OnTokenForAutoKey,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr()));
}

void BrowseokayTotpService::OnTokenForAutoKey(
    base::WeakPtr<Profile> profile_weak,
    std::string bearer_token) {
  Profile* profile = profile_weak.get();
  ProfileVaultState* state = profile ? GetOrCreateState(profile) : nullptr;
  auto factory = UrlLoaderFactoryFor(profile);
  if (!profile || !state || !factory || bearer_token.empty()) {
    std::vector<base::OnceCallback<void(bool ok, std::string error)>> cbs;
    std::string err = bearer_token.empty() ? "请先登录 Browseokay 账号"
                                           : "网络服务不可用";
    if (state) {
      state->auto_key_in_progress = false;
      if (!bearer_token.empty()) {
        state->sync_error = err;
      }
      cbs.swap(state->pending_auto_key_callbacks);
      NotifyObservers(profile);
    }
    for (auto& cb : cbs) {
      if (cb) {
        std::move(cb).Run(false, err);
      }
    }
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(kVaultAutoKeyUrl);
  req->method = "POST";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader("Authorization", "Bearer " + bearer_token);

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kVaultTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  auto* raw_loader = loader.get();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayTotpService::OnAutoKeyResponse,
                     weak_factory_.GetWeakPtr(), profile_weak,
                     std::move(loader)),
      kMaxVaultResponseBytes);
}

void BrowseokayTotpService::OnAutoKeyResponse(
    base::WeakPtr<Profile> profile_weak,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  Profile* profile = profile_weak.get();
  ProfileVaultState* state = profile ? GetOrCreateState(profile) : nullptr;
  if (!profile || !state) {
    return;
  }

  state->auto_key_in_progress = false;
  std::vector<base::OnceCallback<void(bool ok, std::string error)>> cbs;
  cbs.swap(state->pending_auto_key_callbacks);

  auto fail_all = [&](std::string err) {
    state->sync_error = err;
    NotifyObservers(profile);
    for (auto& cb : cbs) {
      if (cb) {
        std::move(cb).Run(false, err);
      }
    }
  };

  const int status = HttpStatusCode(loader.get());
  if (status < 200 || status >= 300 || !response_body) {
    fail_all(ExtractServerError(response_body, status));
    return;
  }

  auto dict = base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  if (!dict) {
    fail_all("云端同步密钥响应格式异常");
    return;
  }
  const std::string* vk_b64 = dict->FindString("vault_key");
  std::optional<std::vector<uint8_t>> vk_bytes =
      vk_b64 ? base::Base64Decode(*vk_b64) : std::nullopt;
  if (!vk_bytes || vk_bytes->size() != 32) {
    fail_all("云端同步密钥长度无效");
    return;
  }

  std::array<uint8_t, 32> key_arr{};
  std::copy(vk_bytes->begin(), vk_bytes->end(), key_arr.begin());
  state->vault_key = key_arr;
  state->has_remote_keyring = true;
  state->key_version = dict->FindInt("key_version").value_or(1);
  state->initial_sync_done = true;
  state->sync_error.clear();
  for (TotpEntry& e : state->entries) {
    if (!e.deleted && e.cloud_version == 0) {
      e.dirty = true;
    }
  }
  SaveVault(profile);
  NotifyObservers(profile);

  SyncNow(
      profile,
      base::BindOnce(
          [](std::vector<base::OnceCallback<void(bool ok, std::string error)>>
                 waiters,
             bool ok, std::string err) {
            for (auto& cb : waiters) {
              if (cb) {
                std::move(cb).Run(ok, err);
              }
            }
          },
          std::move(cbs)));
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
  if (!IsCloudSyncEnabled(target)) {
    if (done) {
      std::move(done).Run(false, "云端加密同步已关闭");
    }
    return;
  }
  if (!state->vault_key) {
    EnsureAutoSyncReady(target, std::move(done));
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
        if (existing_it != state->entries.end() && !existing_it->deleted) {
          existing_it->deleted = true;
          existing_it->dirty = false;
          existing_it->cloud_version = 0;
          existing_it->updated_at_ms = NowMillis();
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
  body.Set("expected_version",
           static_cast<int>(std::clamp<int64_t>(
               it->cloud_version, 0, std::numeric_limits<int>::max())));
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
    for (auto it = state->entries.begin(); it != state->entries.end(); ++it) {
      if (it->id == entry_id) {
        if (it->updated_at_ms <= 0) {
          state->entries.erase(it);
        } else {
          it->dirty = false;
          it->cloud_version = 0;
        }
        break;
      }
    }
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
      state->initial_sync_done = false;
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
                       if (!self || !p || !self->IsCloudSyncEnabled(p)) {
                         return;
                       }
                       ProfileVaultState* st = self->FindState(p)
                                                   ? self->GetOrCreateState(p)
                                                   : nullptr;
                       if (st && ver > st->last_sync_version) {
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

void BrowseokayTotpService::TriggerInitialAutoSyncIfNeeded(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  ProfileVaultState* state = GetOrCreateState(target);
  if (!target || !state || !IsCloudSyncEnabled(target) ||
      state->initial_sync_done || state->sync_in_progress ||
      state->auto_key_in_progress) {
    return;
  }
  if (!BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    return;
  }
  state->initial_sync_done = true;
  if (!state->vault_key) {
    EnsureAutoSyncReady(target, base::DoNothing());
  } else {
    SyncNow(target, base::DoNothing());
  }
}

void BrowseokayTotpService::NotifyObservers(Profile* profile) {
  for (Observer& obs : observers_) {
    obs.OnTotpVaultChanged(profile);
  }
}

}  // namespace browseokay::totp
