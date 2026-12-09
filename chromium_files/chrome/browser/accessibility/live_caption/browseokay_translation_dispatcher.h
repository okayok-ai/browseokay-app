// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_ACCESSIBILITY_LIVE_CAPTION_BROWSEOKAY_TRANSLATION_DISPATCHER_H_
#define CHROME_BROWSER_ACCESSIBILITY_LIVE_CAPTION_BROWSEOKAY_TRANSLATION_DISPATCHER_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "components/live_caption/translation_dispatcher.h"
#include "services/network/public/cpp/simple_url_loader.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace captions {

// Dispatches Chromium Live Translate requests to Browseokay's /v1/translate
// endpoint (defaulting to Qwen3.7 Flash or user-selected translate model) so
// Live Translate works without a Google Cloud Translation API key.
class BrowseokayTranslationDispatcher : public TranslationDispatcher {
 public:
  explicit BrowseokayTranslationDispatcher(
      content::BrowserContext* browser_context);
  ~BrowseokayTranslationDispatcher() override;

  BrowseokayTranslationDispatcher(const BrowseokayTranslationDispatcher&) =
      delete;
  BrowseokayTranslationDispatcher& operator=(
      const BrowseokayTranslationDispatcher&) = delete;

  void GetTranslation(std::string_view result,
                      std::string_view source_language,
                      std::string_view target_language,
                      TranslateEventCallback callback) override;

 private:
  void OnTokenFetched(std::string text,
                      std::string target_language,
                      TranslateEventCallback callback,
                      std::string token);

  void OnURLLoadComplete(std::unique_ptr<network::SimpleURLLoader> loader,
                         std::string original_text,
                         TranslateEventCallback callback,
                         std::optional<std::string> response_body);

  raw_ptr<content::BrowserContext> browser_context_;
  std::string session_id_;
  base::WeakPtrFactory<BrowseokayTranslationDispatcher> weak_factory_{this};
};

}  // namespace captions

#endif  // CHROME_BROWSER_ACCESSIBILITY_LIVE_CAPTION_BROWSEOKAY_TRANSLATION_DISPATCHER_H_
