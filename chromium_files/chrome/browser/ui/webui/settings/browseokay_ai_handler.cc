// Copyright 2026 Okayok AI

#include "chrome/browser/ui/webui/settings/browseokay_ai_handler.h"

#include <array>
#include <cstdint>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/totp/totp_crypto.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/soda/constants.h"
#include "components/soda/soda_installer.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace settings {

namespace {

constexpr char kModelsEndpoint[] = "https://api.browseokay.okayok.ai/v1/models";
constexpr size_t kMaxModelsResponseBytes = 512 * 1024;

constexpr net::NetworkTrafficAnnotationTag kModelsFetchAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_ai_models_catalog", R"(
      semantics {
        sender: "Browseokay AI Settings"
        description:
          "Fetches available local and cloud AI models from "
          "api.browseokay.okayok.ai for chrome://settings/ai."
        trigger: "User opens chrome://settings/ai."
        data: "Static GET request; no user data sent."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Shown in chrome://settings/ai."
      })");

struct ExpectedModelFile {
  const char* name;
  int64_t expected_bytes;
};

constexpr std::array<ExpectedModelFile, 3> kExpectedLocalAsrFiles = {{
    {"silero_vad.onnx", 643854},
    {"tokens.txt", 315894},
    {"model.int8.onnx", 239233841},
}};

base::DictValue InspectLocalAsrModelOnPool() {
  base::DictValue info;
  base::FilePath dir =
      speech::GetSodaLanguagePacksDirectory().AppendASCII("sensevoice-int8");
  int files_present = 0;
  int64_t total_bytes = 0;
  bool all_exact = !dir.empty();
  if (!dir.empty()) {
    for (const auto& f : kExpectedLocalAsrFiles) {
      std::optional<int64_t> sz = base::GetFileSize(dir.AppendASCII(f.name));
      if (sz.has_value() && *sz > 0) {
        files_present++;
        total_bytes += *sz;
        if (*sz != f.expected_bytes) {
          all_exact = false;
        }
      } else {
        all_exact = false;
      }
    }
  }
  info.Set("installed", all_exact && files_present == 3);
  info.Set("filesPresent", files_present);
  info.Set("totalBytes", static_cast<double>(total_bytes));
  info.Set("path", dir.AsUTF8Unsafe());
  return info;
}

base::DictValue DeleteAndInspectLocalAsrModelOnPool() {
  base::FilePath dir =
      speech::GetSodaLanguagePacksDirectory().AppendASCII("sensevoice-int8");
  if (!dir.empty() && base::PathExists(dir)) {
    base::DeletePathRecursively(dir);
  }
  return InspectLocalAsrModelOnPool();
}

base::ListValue BuildFallbackModelsList() {
  base::ListValue list;
  base::DictValue local;
  local.Set("id", "local:sensevoice-int8");
  local.Set("capability", "asr");
  local.Set("runtime", "local");
  local.Set("provider", "sherpa-onnx");
  local.Set("name", "SenseVoice-Small (INT8)");
  local.Set("description", "本地离线多语种语音识别（中/英/日/韩/粤）");
  local.Set("creditsCost", 0);
  local.Set("default", true);
  list.Append(std::move(local));
  return list;
}

const char* PrefForCapability(const std::string& capability) {
  if (capability == "asr") {
    return browseokay::kAiAsrModelPref;
  }
  if (capability == "translate") {
    return browseokay::kAiTranslateModelPref;
  }
  if (capability == "vision") {
    return browseokay::kAiVisionModelPref;
  }
  if (capability == "chat") {
    return browseokay::kAiChatModelPref;
  }
  return nullptr;
}

}  // namespace

BrowseokayAiHandler::BrowseokayAiHandler() = default;
BrowseokayAiHandler::~BrowseokayAiHandler() {
  browseokay::totp::BrowseokayTotpService::GetInstance()->RemoveObserver(this);
}

void BrowseokayAiHandler::RegisterMessages() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  web_ui()->RegisterMessageCallback(
      "getBrowseokayAiState",
      base::BindRepeating(&BrowseokayAiHandler::HandleGetBrowseokayAiState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setBrowseokayAiModel",
      base::BindRepeating(&BrowseokayAiHandler::HandleSetBrowseokayAiModel,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "downloadLocalAsrModel",
      base::BindRepeating(&BrowseokayAiHandler::HandleDownloadLocalAsrModel,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "deleteLocalAsrModel",
      base::BindRepeating(&BrowseokayAiHandler::HandleDeleteLocalAsrModel,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "openBrowseokayAiUrl",
      base::BindRepeating(&BrowseokayAiHandler::HandleOpenBrowseokayAiUrl,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "getBrowseokayTotpState",
      base::BindRepeating(&BrowseokayAiHandler::HandleGetBrowseokayTotpState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "addBrowseokayTotp",
      base::BindRepeating(&BrowseokayAiHandler::HandleAddBrowseokayTotp,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "deleteBrowseokayTotp",
      base::BindRepeating(&BrowseokayAiHandler::HandleDeleteBrowseokayTotp,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "restoreBrowseokayTotp",
      base::BindRepeating(&BrowseokayAiHandler::HandleRestoreBrowseokayTotp,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "purgeBrowseokayTotp",
      base::BindRepeating(&BrowseokayAiHandler::HandlePurgeBrowseokayTotp,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "purgeAllDeletedBrowseokayTotp",
      base::BindRepeating(
          &BrowseokayAiHandler::HandlePurgeAllDeletedBrowseokayTotp,
          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setBrowseokayTotpTouchId",
      base::BindRepeating(&BrowseokayAiHandler::HandleSetBrowseokayTotpTouchId,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setBrowseokayTotpCloudSync",
      base::BindRepeating(
          &BrowseokayAiHandler::HandleSetBrowseokayTotpCloudSync,
          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setBrowseokayTotpAgentAutofill",
      base::BindRepeating(
          &BrowseokayAiHandler::HandleSetBrowseokayTotpAgentAutofill,
          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setBrowseokayTotpAgentReadCode",
      base::BindRepeating(
          &BrowseokayAiHandler::HandleSetBrowseokayTotpAgentReadCode,
          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "syncBrowseokayVault",
      base::BindRepeating(&BrowseokayAiHandler::HandleSyncBrowseokayVault,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "exportBrowseokayTotp",
      base::BindRepeating(&BrowseokayAiHandler::HandleExportBrowseokayTotp,
                          base::Unretained(this)));
}

void BrowseokayAiHandler::OnJavascriptAllowed() {
  browseokay::totp::BrowseokayTotpService::GetInstance()->AddObserver(this);
}

void BrowseokayAiHandler::OnJavascriptDisallowed() {
  browseokay::totp::BrowseokayTotpService::GetInstance()->RemoveObserver(this);
  weak_factory_.InvalidateWeakPtrs();
}

void BrowseokayAiHandler::OnTotpVaultChanged(Profile* profile) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  Profile* my_profile = Profile::FromWebUI(web_ui());
  if (!my_profile || my_profile->GetOriginalProfile() != profile) {
    return;
  }
  FireWebUIListener("browseokay-totp-updated", BuildTotpStateDict(my_profile));
}

void BrowseokayAiHandler::HandleGetBrowseokayAiState(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();

  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&InspectLocalAsrModelOnPool),
      base::BindOnce(&BrowseokayAiHandler::OnLocalModelInspected,
                     weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::OnLocalModelInspected(std::string callback_id,
                                                base::DictValue local_info) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  Profile* profile = Profile::FromWebUI(web_ui());
  auto factory = profile ? profile->GetDefaultStoragePartition()
                               ->GetURLLoaderFactoryForBrowserProcess()
                         : nullptr;
  if (!factory) {
    OnModelsFetched(std::move(callback_id), std::move(local_info), nullptr,
                    std::nullopt);
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(kModelsEndpoint);
  req->method = "GET";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kModelsFetchAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->SetTimeoutDuration(base::Seconds(10));

  network::SimpleURLLoader* raw_loader = loader.get();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayAiHandler::OnModelsFetched,
                     weak_factory_.GetWeakPtr(), std::move(callback_id),
                     std::move(local_info), std::move(loader)),
      kMaxModelsResponseBytes);
}

void BrowseokayAiHandler::OnModelsFetched(
    std::string callback_id,
    base::DictValue local_info,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  if (!IsJavascriptAllowed()) {
    return;
  }

  bool offline = true;
  base::ListValue models_list;
  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }
  if (response_body && status_code == 200) {
    if (auto dict =
            base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC)) {
      if (base::ListValue* remote_models = dict->FindList("models")) {
        models_list = std::move(*remote_models);
        offline = false;
      }
    }
  }
  if (models_list.empty()) {
    models_list = BuildFallbackModelsList();
  }

  Profile* profile = Profile::FromWebUI(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;

  base::DictValue selected;
  selected.Set("asr", prefs ? prefs->GetString(browseokay::kAiAsrModelPref)
                            : "local:sensevoice-int8");
  selected.Set("translate",
               prefs ? prefs->GetString(browseokay::kAiTranslateModelPref) : "");
  selected.Set("vision",
               prefs ? prefs->GetString(browseokay::kAiVisionModelPref) : "");
  selected.Set("chat",
               prefs ? prefs->GetString(browseokay::kAiChatModelPref) : "");

  browseokay::AccountState account =
      browseokay::BrowseokayAccountService::GetInstance()->GetState(profile);

  base::DictValue result;
  result.Set("offline", offline);
  result.Set("models", std::move(models_list));
  result.Set("selected", std::move(selected));
  result.Set("localModel", std::move(local_info));
  result.Set("account", account.ToDict());

  ResolveJavascriptCallback(base::Value(callback_id), std::move(result));
}

void BrowseokayAiHandler::HandleSetBrowseokayAiModel(
    const base::ListValue& args) {
  if (args.size() < 3 || !args[0].is_string() || !args[1].is_string() ||
      !args[2].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string& callback_id = args[0].GetString();
  const std::string& capability = args[1].GetString();
  const std::string& model_id = args[2].GetString();

  const char* pref_name = PrefForCapability(capability);
  Profile* profile = Profile::FromWebUI(web_ui());
  if (!pref_name || !profile || !profile->GetPrefs()) {
    RejectJavascriptCallback(base::Value(callback_id),
                             base::Value("Invalid capability or profile"));
    return;
  }
  profile->GetPrefs()->SetString(pref_name, model_id);
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(true));
}

void BrowseokayAiHandler::HandleDownloadLocalAsrModel(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string& callback_id = args[0].GetString();

  if (auto* installer = speech::SodaInstaller::GetInstance();
      installer && g_browser_process && g_browser_process->local_state()) {
    installer->InstallLanguage("zh-CN", g_browser_process->local_state());
  }
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(true));
}

void BrowseokayAiHandler::HandleDeleteLocalAsrModel(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();

  if (auto* installer = speech::SodaInstaller::GetInstance();
      installer && g_browser_process && g_browser_process->local_state()) {
    installer->UninstallLanguage("zh-CN", g_browser_process->local_state());
  }

  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&DeleteAndInspectLocalAsrModelOnPool),
      base::BindOnce(&BrowseokayAiHandler::OnLocalModelDeleted,
                     weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::OnLocalModelDeleted(std::string callback_id,
                                              base::DictValue local_info) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  ResolveJavascriptCallback(base::Value(callback_id), std::move(local_info));
}

void BrowseokayAiHandler::HandleOpenBrowseokayAiUrl(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  GURL target(args[0].GetString());
  if (!target.is_valid() || !target.SchemeIs("https") ||
      target.host() != "browseokay.okayok.ai") {
    return;
  }
  if (content::WebContents* wc = web_ui()->GetWebContents()) {
    wc->OpenURL(
        content::OpenURLParams(target, content::Referrer(),
                               WindowOpenDisposition::NEW_FOREGROUND_TAB,
                               ui::PAGE_TRANSITION_LINK, false),
        base::NullCallback());
  }
}

base::DictValue BrowseokayAiHandler::BuildTotpStateDict(Profile* profile) const {
  auto* svc = browseokay::totp::BrowseokayTotpService::GetInstance();
  base::ListValue entries_list;
  for (const auto& item : svc->GetEntriesSnapshot(profile)) {
    base::DictValue d;
    d.Set("id", item.id);
    d.Set("issuer", item.issuer);
    d.Set("account", item.account);
    base::ListValue doms;
    for (const auto& dom : item.domains) {
      doms.Append(dom);
    }
    d.Set("domains", std::move(doms));
    d.Set("code", item.code);
    d.Set("remainingSeconds", item.remaining_seconds);
    d.Set("period", item.period);
    d.Set("digits", item.digits);
    d.Set("algorithm", item.algorithm);
    d.Set("dirty", item.dirty);
    entries_list.Append(std::move(d));
  }

  const auto vault = svc->GetVaultStatus(profile);
  base::DictValue vault_dict;
  vault_dict.Set("signedIn", vault.signed_in);
  vault_dict.Set("cloudSyncEnabled", vault.cloud_sync_enabled);
  vault_dict.Set("allowAgentAutofill", vault.allow_agent_autofill);
  vault_dict.Set("allowAgentReadCode", vault.allow_agent_read_code);
  vault_dict.Set("unlocked", vault.unlocked);
  vault_dict.Set("hasRemoteKeyring", vault.has_remote_keyring);
  vault_dict.Set("syncInProgress", vault.sync_in_progress);
  vault_dict.Set("keyVersion", vault.key_version);
  vault_dict.Set("lastSyncVersion", static_cast<double>(vault.last_sync_version));
  vault_dict.Set("syncError", vault.sync_error);

  const bool require_touch_id =
      profile && profile->GetPrefs() &&
      profile->GetPrefs()->GetBoolean(browseokay::kTotpRequireTouchIdPref);

  base::ListValue deleted_list;
  for (const auto& item : svc->GetDeletedEntriesSnapshot(profile)) {
    base::DictValue d;
    d.Set("id", item.id);
    d.Set("issuer", item.issuer);
    d.Set("account", item.account);
    base::ListValue doms;
    for (const auto& dom : item.domains) {
      doms.Append(dom);
    }
    d.Set("domains", std::move(doms));
    d.Set("daysRemaining", item.days_remaining);
    d.Set("deletedAtMs", static_cast<double>(item.deleted_at_ms));
    deleted_list.Append(std::move(d));
  }

  base::DictValue out;
  out.Set("entries", std::move(entries_list));
  out.Set("deletedEntries", std::move(deleted_list));
  out.Set("vault", std::move(vault_dict));
  out.Set("requireTouchId", require_touch_id);
  out.Set("selfTestPassed",
          browseokay::totp::RunTotpCryptoSelfTest(nullptr));
  return out;
}

void BrowseokayAiHandler::HandleGetBrowseokayTotpState(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()->EnsureLoaded(
      profile,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id) {
            if (!self || !self->IsJavascriptAllowed()) {
              return;
            }
            Profile* p = Profile::FromWebUI(self->web_ui());
            self->ResolveJavascriptCallback(base::Value(cb_id),
                                            self->BuildTotpStateDict(p));
          },
          weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandleAddBrowseokayTotp(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_dict()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  const base::DictValue& payload = args[1].GetDict();
  Profile* profile = Profile::FromWebUI(web_ui());
  auto* svc = browseokay::totp::BrowseokayTotpService::GetInstance();

  if (const std::string* uri = payload.FindString("uri");
      uri && !uri->empty()) {
    const std::string domain =
        payload.FindString("domain") ? *payload.FindString("domain") : "";
    svc->AddFromUri(
        profile, *uri, domain,
        base::BindOnce(
            [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
               int added, std::string msg) {
              if (!self || !self->IsJavascriptAllowed()) {
                return;
              }
              base::DictValue res;
              res.Set("ok", added > 0);
              res.Set("addedCount", added);
              res.Set("message", std::move(msg));
              self->ResolveJavascriptCallback(base::Value(cb_id),
                                              std::move(res));
            },
            weak_factory_.GetWeakPtr(), std::move(callback_id)));
    return;
  }

  std::string issuer =
      payload.FindString("issuer") ? *payload.FindString("issuer") : "";
  std::string account =
      payload.FindString("account") ? *payload.FindString("account") : "";
  std::string secret =
      payload.FindString("secret") ? *payload.FindString("secret") : "";
  std::vector<std::string> domains;
  if (const std::string* dom = payload.FindString("domain");
      dom && !dom->empty()) {
    domains.push_back(*dom);
  }
  int digits = payload.FindInt("digits").value_or(6);
  int period = payload.FindInt("period").value_or(30);
  auto algo = browseokay::totp::AlgorithmFromString(
      payload.FindString("algorithm") ? *payload.FindString("algorithm")
                                      : "SHA1");

  svc->AddManualEntry(
      profile, std::move(issuer), std::move(account), std::move(secret),
      std::move(domains), digits, period, algo,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
             bool ok, std::string msg) {
            if (!self || !self->IsJavascriptAllowed()) {
              return;
            }
            base::DictValue res;
            res.Set("ok", ok);
            res.Set("addedCount", ok ? 1 : 0);
            res.Set("message", msg.empty() ? (ok ? "已添加 2FA 账号" : "添加失败")
                                           : std::move(msg));
            self->ResolveJavascriptCallback(base::Value(cb_id),
                                            std::move(res));
          },
          weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandleDeleteBrowseokayTotp(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()->DeleteEntry(
      profile, args[1].GetString(),
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
             bool ok) {
            if (!self || !self->IsJavascriptAllowed()) {
              return;
            }
            base::DictValue res;
            res.Set("ok", ok);
            res.Set("error", ok ? "" : "未找到该 2FA 账号");
            self->ResolveJavascriptCallback(base::Value(cb_id),
                                            base::Value(std::move(res)));
          },
          weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandleRestoreBrowseokayTotp(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()->RestoreEntry(
      profile, args[1].GetString(),
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
             bool ok) {
            if (!self || !self->IsJavascriptAllowed()) {
              return;
            }
            base::DictValue res;
            res.Set("ok", ok);
            self->ResolveJavascriptCallback(base::Value(cb_id),
                                            base::Value(std::move(res)));
          },
          weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandlePurgeBrowseokayTotp(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()
      ->PurgeDeletedEntryWithAuth(
          profile, args[1].GetString(),
          base::BindOnce(
              [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
                 bool ok, std::string err) {
                if (!self || !self->IsJavascriptAllowed()) {
                  return;
                }
                base::DictValue res;
                res.Set("ok", ok);
                res.Set("error", std::move(err));
                self->ResolveJavascriptCallback(base::Value(cb_id),
                                                base::Value(std::move(res)));
              },
              weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandlePurgeAllDeletedBrowseokayTotp(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()
      ->PurgeAllDeletedEntriesWithAuth(
          profile,
          base::BindOnce(
              [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
                 bool ok, int purged_count, std::string err) {
                if (!self || !self->IsJavascriptAllowed()) {
                  return;
                }
                base::DictValue res;
                res.Set("ok", ok);
                res.Set("purgedCount", purged_count);
                res.Set("error", std::move(err));
                self->ResolveJavascriptCallback(base::Value(cb_id),
                                                base::Value(std::move(res)));
              },
              weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandleSetBrowseokayTotpTouchId(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_bool()) {
    return;
  }
  AllowJavascript();
  const std::string& callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  if (profile && profile->GetPrefs()) {
    profile->GetPrefs()->SetBoolean(browseokay::kTotpRequireTouchIdPref,
                                    args[1].GetBool());
  }
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(true));
}

void BrowseokayAiHandler::HandleSetBrowseokayTotpCloudSync(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_bool()) {
    return;
  }
  AllowJavascript();
  const std::string& callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()->SetCloudSyncEnabled(
      profile, args[1].GetBool());
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(true));
}

void BrowseokayAiHandler::HandleSetBrowseokayTotpAgentAutofill(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_bool()) {
    return;
  }
  AllowJavascript();
  const std::string& callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()
      ->SetAgentAutofillAllowed(profile, args[1].GetBool());
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(true));
}

void BrowseokayAiHandler::HandleSetBrowseokayTotpAgentReadCode(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_bool()) {
    return;
  }
  AllowJavascript();
  const std::string& callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()
      ->SetAgentReadCodeAllowed(profile, args[1].GetBool());
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(true));
}

void BrowseokayAiHandler::HandleSyncBrowseokayVault(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()->SyncNow(
      profile,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
             bool ok, std::string err) {
            if (!self || !self->IsJavascriptAllowed()) {
              return;
            }
            base::DictValue res;
            res.Set("ok", ok);
            res.Set("error", std::move(err));
            self->ResolveJavascriptCallback(base::Value(cb_id),
                                            std::move(res));
          },
          weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

void BrowseokayAiHandler::HandleExportBrowseokayTotp(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  std::string callback_id = args[0].GetString();
  Profile* profile = Profile::FromWebUI(web_ui());
  browseokay::totp::BrowseokayTotpService::GetInstance()->ExportOtpAuthUris(
      profile,
      base::BindOnce(
          [](base::WeakPtr<BrowseokayAiHandler> self, std::string cb_id,
             bool ok, std::vector<std::string> uris, std::string err) {
            if (!self || !self->IsJavascriptAllowed()) {
              return;
            }
            base::DictValue res;
            res.Set("ok", ok);
            res.Set("error", std::move(err));
            base::ListValue uri_list;
            for (const auto& u : uris) {
              uri_list.Append(u);
            }
            res.Set("uris", std::move(uri_list));
            self->ResolveJavascriptCallback(base::Value(cb_id),
                                            std::move(res));
          },
          weak_factory_.GetWeakPtr(), std::move(callback_id)));
}

}  // namespace settings
