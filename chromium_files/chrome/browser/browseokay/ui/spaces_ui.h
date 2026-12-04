// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACES_UI_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACES_UI_H_

#include <string_view>

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"

namespace browseokay {

class BrowseokaySpacesUI;

class BrowseokaySpacesUIConfig
    : public content::DefaultWebUIConfig<BrowseokaySpacesUI> {
 public:
  BrowseokaySpacesUIConfig();
};

class BrowseokaySpacesUI : public content::WebUIController {
 public:
  explicit BrowseokaySpacesUI(content::WebUI* web_ui);
  BrowseokaySpacesUI(const BrowseokaySpacesUI&) = delete;
  BrowseokaySpacesUI& operator=(const BrowseokaySpacesUI&) = delete;
  ~BrowseokaySpacesUI() override;

  static constexpr std::string_view GetWebUIName() {
    return "BrowseokaySpaces";
  }
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACES_UI_H_
