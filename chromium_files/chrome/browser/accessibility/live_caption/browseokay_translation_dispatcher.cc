// Copyright 2026 Okayok AI

#include "chrome/browser/accessibility/live_caption/browseokay_translation_dispatcher.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "base/types/expected.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "net/base/net_errors.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace captions {

namespace {

constexpr char kBrowseokayTranslateEndpoint[] =
    "https://api.browseokay.okayok.ai/v1/translate";
constexpr size_t kMaxTranslateResponseBytes = 256 * 1024;

constexpr net::NetworkTrafficAnnotationTag kBrowseokayLiveTranslateAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_live_translate", R"(
      semantics {
        sender: "Browseokay Live Translate"
        description:
          "Translates real-time Live Caption speech transcripts using "
          "Browseokay's /v1/translate backend when Live Translate is enabled."
        trigger:
          "User enables Live Translate and plays media whose language differs "
          "from the target translation language."
        data: "Caption text segment, target language tag, and session ID."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Configured in chrome://settings/accessibility and chrome://settings/ai."
      })");

}  // namespace

BrowseokayTranslationDispatcher::BrowseokayTranslationDispatcher(
    content::BrowserContext* browser_context)
    : browser_context_(browser_context),
      session_id_("live-translate-" +
                  base::Uuid::GenerateRandomV4().AsLowercaseString()) {}

BrowseokayTranslationDispatcher::~BrowseokayTranslationDispatcher() = default;

void BrowseokayTranslationDispatcher::GetTranslation(
    std::string_view result,
    std::string_view /*source_language*/,
    std::string_view target_language,
    TranslateEventCallback callback) {
  std::string trimmed(base::TrimWhitespaceASCII(result, base::TRIM_ALL));
  if (trimmed.empty() || !browser_context_) {
    std::move(callback).Run(base::ok(std::string(result)));
    return;
  }

  Profile* profile = Profile::FromBrowserContext(browser_context_);
  if (!profile) {
    std::move(callback).Run(base::ok(std::string(result)));
    return;
  }

  browseokay::BrowseokayAccountService::GetInstance()->GetBearerToken(
      profile->GetOriginalProfile(),
      base::BindOnce(&BrowseokayTranslationDispatcher::OnTokenFetched,
                     weak_factory_.GetWeakPtr(), std::string(result),
                     std::string(target_language), std::move(callback)));
}

void BrowseokayTranslationDispatcher::OnTokenFetched(
    std::string text,
    std::string target_language,
    TranslateEventCallback callback,
    std::string token) {
  if (!browser_context_) {
    std::move(callback).Run(base::ok(std::move(text)));
    return;
  }

  base::ListValue texts;
  texts.Append(text);

  base::DictValue req_dict;
  req_dict.Set("from", "auto");
  req_dict.Set("to", target_language);
  req_dict.Set("texts", std::move(texts));
  req_dict.Set("pageSessionId", session_id_);
  req_dict.Set("stream", false);

  Profile* profile = Profile::FromBrowserContext(browser_context_);
  if (profile && profile->GetPrefs()) {
    std::string model =
        profile->GetPrefs()->GetString(browseokay::kAiTranslateModelPref);
    if (!model.empty()) {
      req_dict.Set("model", model);
    }
  }

  std::optional<std::string> req_json = base::WriteJson(req_dict);
  if (!req_json) {
    std::move(callback).Run(base::ok(std::move(text)));
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(kBrowseokayTranslateEndpoint);
  req->method = net::HttpRequestHeaders::kPostMethod;
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  if (!token.empty()) {
    req->headers.SetHeader(net::HttpRequestHeaders::kAuthorization,
                           "Bearer " + token);
  }

  auto loader = network::SimpleURLLoader::Create(
      std::move(req), kBrowseokayLiveTranslateAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->AttachStringForUpload(*req_json, "application/json");
  loader->SetTimeoutDuration(base::Seconds(15));

  network::SimpleURLLoader* raw_loader = loader.get();
  auto factory = browser_context_->GetDefaultStoragePartition()
                     ->GetURLLoaderFactoryForBrowserProcess();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayTranslationDispatcher::OnURLLoadComplete,
                     weak_factory_.GetWeakPtr(), std::move(loader), text,
                     std::move(callback)),
      kMaxTranslateResponseBytes);
}

void BrowseokayTranslationDispatcher::OnURLLoadComplete(
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::string original_text,
    TranslateEventCallback callback,
    std::optional<std::string> response_body) {
  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  if (response_body && status_code >= 200 && status_code < 300) {
    if (auto dict =
            base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC)) {
      if (const base::ListValue* list = dict->FindList("translations")) {
        if (!list->empty() && (*list)[0].is_string()) {
          std::string translated(
              base::TrimWhitespaceASCII((*list)[0].GetString(), base::TRIM_ALL));
          if (!translated.empty()) {
            std::move(callback).Run(base::ok(std::move(translated)));
            return;
          }
        }
      }
    }
  }

  LOG(WARNING) << "BrowseokayTranslationDispatcher /v1/translate fallback: "
               << "status=" << status_code
               << " net_error=" << (loader ? loader->NetError() : 0);
  std::move(callback).Run(base::ok(std::move(original_text)));
}

}  // namespace captions
