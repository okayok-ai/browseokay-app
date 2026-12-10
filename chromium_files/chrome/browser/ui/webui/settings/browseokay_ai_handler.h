// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_UI_WEBUI_SETTINGS_BROWSEOKAY_AI_HANDLER_H_
#define CHROME_BROWSER_UI_WEBUI_SETTINGS_BROWSEOKAY_AI_HANDLER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"

namespace network {
class SimpleURLLoader;
}

namespace settings {

// WebUI handler for chrome://settings/ai ("Browseokay AI"):
// fetches the live model catalog from https://api.browseokay.okayok.ai/v1/models,
// manages local SenseVoice model files, persists user model selections, and
// manages the built-in E2EE 2FA/TOTP Authenticator.
class BrowseokayAiHandler : public SettingsPageUIHandler,
                            public browseokay::totp::BrowseokayTotpService::Observer {
 public:
  BrowseokayAiHandler();
  BrowseokayAiHandler(const BrowseokayAiHandler&) = delete;
  BrowseokayAiHandler& operator=(const BrowseokayAiHandler&) = delete;
  ~BrowseokayAiHandler() override;

  // SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // browseokay::totp::BrowseokayTotpService::Observer:
  void OnTotpVaultChanged(Profile* profile) override;

 private:
  void HandleGetBrowseokayAiState(const base::ListValue& args);
  void HandleSetBrowseokayAiModel(const base::ListValue& args);
  void HandleDownloadLocalAsrModel(const base::ListValue& args);
  void HandleDeleteLocalAsrModel(const base::ListValue& args);
  void HandleOpenBrowseokayAiUrl(const base::ListValue& args);

  void HandleGetBrowseokayTotpState(const base::ListValue& args);
  void HandleAddBrowseokayTotp(const base::ListValue& args);
  void HandleDeleteBrowseokayTotp(const base::ListValue& args);
  void HandleRestoreBrowseokayTotp(const base::ListValue& args);
  void HandlePurgeBrowseokayTotp(const base::ListValue& args);
  void HandlePurgeAllDeletedBrowseokayTotp(const base::ListValue& args);
  void HandleSetBrowseokayTotpTouchId(const base::ListValue& args);
  void HandleSetBrowseokayTotpCloudSync(const base::ListValue& args);
  void HandleSetBrowseokayTotpAgentAutofill(const base::ListValue& args);
  void HandleSetBrowseokayTotpAgentReadCode(const base::ListValue& args);
  void HandleSyncBrowseokayVault(const base::ListValue& args);
  void HandleExportBrowseokayTotp(const base::ListValue& args);

  base::DictValue BuildTotpStateDict(Profile* profile) const;

  void OnLocalModelInspected(std::string callback_id, base::DictValue local_info);
  void OnModelsFetched(std::string callback_id,
                       base::DictValue local_info,
                       std::unique_ptr<network::SimpleURLLoader> loader,
                       std::optional<std::string> response_body);
  void OnLocalModelDeleted(std::string callback_id, base::DictValue local_info);

  base::WeakPtrFactory<BrowseokayAiHandler> weak_factory_{this};
};

}  // namespace settings

#endif  // CHROME_BROWSER_UI_WEBUI_SETTINGS_BROWSEOKAY_AI_HANDLER_H_
