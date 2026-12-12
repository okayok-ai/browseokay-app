// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_UI_WEBUI_NEW_TAB_PAGE_BROWSEOKAY_NTP_HANDLER_H_
#define CHROME_BROWSER_UI_WEBUI_NEW_TAB_PAGE_BROWSEOKAY_NTP_HANDLER_H_

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "components/prefs/pref_change_registrar.h"
#include "content/public/browser/web_ui_message_handler.h"

class Profile;

namespace content {
class WebUIDataSource;
}  // namespace content

namespace network {
class SimpleURLLoader;
}

void InstallBrowseokayIconRequestFilter(Profile* profile,
                                        content::WebUIDataSource* source);

// Handles Browseokay New Tab Page preferences, custom site links, self-hosted
// R2 wallpaper catalog fetches (with optional Pixabay search proxy via
// browseokay-sync), live synchronization between NTP tabs and the Customize
// Chrome side panel, and opening the Customize Chrome or Browseokay AI side panel.
class BrowseokayNtpHandler : public content::WebUIMessageHandler {
 public:
  BrowseokayNtpHandler();
  BrowseokayNtpHandler(const BrowseokayNtpHandler&) = delete;
  BrowseokayNtpHandler& operator=(const BrowseokayNtpHandler&) = delete;
  ~BrowseokayNtpHandler() override;

  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

 private:
  void HandleGetState(const base::ListValue& args);
  void HandleSaveState(const base::ListValue& args);
  void HandleResetAll(const base::ListValue& args);
  void HandleFetchCollections(const base::ListValue& args);
  void HandleFetchDaily(const base::ListValue& args);
  void HandleFetchRandom(const base::ListValue& args);
  void HandleSearchWallpapers(const base::ListValue& args);
  void HandleOpenAiSidePanel(const base::ListValue& args);
  void HandleOpenCustomize(const base::ListValue& args);
  void HandleClearPendingAction(const base::ListValue& args);
  void HandleFetchSiteTitle(const base::ListValue& args);
  void HandleGetAccountStatus(const base::ListValue& args);
  void HandleStartSignIn(const base::ListValue& args);
  void HandleCloudFetch(const base::ListValue& args);
  void HandleCloudPush(const base::ListValue& args);
  void HandleListSnapshots(const base::ListValue& args);
  void HandleCreateSnapshot(const base::ListValue& args);
  void HandleRestoreSnapshot(const base::ListValue& args);
  void HandleTrackWallpaper(const base::ListValue& args);

  base::DictValue BuildStateDict();
  void OnNtpPrefChanged();
  void NotifyStateChanged();

  void StartCloudRequest(const std::string& callback_id,
                         const std::string& method,
                         const std::string& path,
                         std::optional<std::string> body_json);
  void OnCloudTokenReady(std::string callback_id,
                         std::string method,
                         std::string path,
                         std::optional<std::string> body_json,
                         std::string token);
  void OnCloudJsonFetched(std::string callback_id,
                          std::optional<std::string> response_body);

  void FetchWallpaperJson(const std::string& callback_id,
                          const std::string& url,
                          bool cache_as_collections);
  void OnWallpaperJsonFetched(std::string callback_id,
                              bool cache_as_collections,
                              std::optional<std::string> response_body);

  void OnSiteHtmlFetched(std::string callback_id,
                         std::optional<std::string> response_body);

  PrefChangeRegistrar pref_registrar_;
  bool is_saving_ = false;
  std::map<std::string, std::unique_ptr<network::SimpleURLLoader>>
      active_loaders_;
  base::WeakPtrFactory<BrowseokayNtpHandler> weak_factory_{this};
};

#endif  // CHROME_BROWSER_UI_WEBUI_NEW_TAB_PAGE_BROWSEOKAY_NTP_HANDLER_H_
