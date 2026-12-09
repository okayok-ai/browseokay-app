// Copyright 2026 Okayok AI

#include "chrome/browser/ui/views/side_panel/browseokay_ai/browseokay_ai_side_panel_view.h"

#include <string>

#include "base/base64.h"
#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/side_panel/side_panel_content_proxy.h"
#include "chrome/browser/ui/side_panel/side_panel_util.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/gfx/geometry/size.h"

namespace {

constexpr int kDefaultSidePanelWidth = 440;

std::string StripCloudPrefix(const std::string& model_id) {
  constexpr std::string_view kPrefix = "cloud:";
  if (model_id.starts_with(kPrefix)) {
    return model_id.substr(kPrefix.size());
  }
  return model_id;
}

std::string BuildStatusPageHtml(const std::string& title,
                                const std::string& subtitle,
                                const std::string& model_id,
                                bool is_error) {
  const std::string esc_title = base::EscapeForHTML(title);
  const std::string esc_sub = base::EscapeForHTML(subtitle);
  const std::string esc_model = base::EscapeForHTML(StripCloudPrefix(model_id));

  std::string action_html;
  std::string spinner_html;
  if (is_error) {
    action_html =
        "<a class=\"btn\" href=\"about:blank#browseokay-retry\">"
        "&#x91CD;&#x8BD5;&#x542F;&#x52A8;</a>";
  } else {
    spinner_html = "<div class=\"spinner\" aria-hidden=\"true\"></div>";
  }

  std::string html =
      "<!doctype html><html><head><meta charset=\"utf-8\">"
      "<meta name=\"color-scheme\" content=\"light dark\">"
      "<style>"
      ":root{--bg:#f8fafc;--card:#ffffff;--fg:#0f172a;--muted:#475569;"
      "--border:#e2e8f0;--accent:#2563eb;}"
      "@media(prefers-color-scheme:dark){"
      ":root{--bg:#111318;--card:#181b22;--fg:#f1f5f9;--muted:#94a3b8;"
      "--border:#282e3b;--accent:#60a5fa;}}"
      "*{box-sizing:border-box}"
      "body{margin:0;min-height:100vh;background:var(--bg);color:var(--fg);"
      "font-family:-apple-system,BlinkMacSystemFont,'PingFang SC',sans-serif;"
      "display:flex;align-items:center;justify-content:center;padding:24px;}"
      ".card{width:100%;max-width:340px;background:var(--card);"
      "border:1px solid var(--border);border-radius:16px;padding:24px;"
      "text-align:center;box-shadow:0 8px 24px rgba(0,0,0,.06);}"
      ".badge{display:inline-flex;align-items:center;gap:6px;font-size:12px;"
      "color:var(--accent);font-weight:600;margin-bottom:14px;}"
      ".spinner{width:28px;height:28px;margin:0 auto 14px;border-radius:50%;"
      "border:3px solid var(--border);border-top-color:var(--accent);"
      "animation:spin .85s linear infinite;}"
      "@keyframes spin{to{transform:rotate(360deg)}}"
      "h1{margin:0 0 8px;font-size:16px;font-weight:600;line-height:1.4;}"
      "p{margin:0 0 14px;font-size:13px;color:var(--muted);line-height:1.55;}"
      ".meta{font-size:11px;color:var(--muted);opacity:.85;margin-bottom:14px;}"
      ".btn{display:inline-block;padding:8px 18px;border-radius:999px;"
      "background:var(--accent);color:#fff;text-decoration:none;font-size:13px;"
      "font-weight:500;}"
      "</style></head><body><div class=\"card\">"
      "<div class=\"badge\">Browseokay AI</div>";
  html += spinner_html;
  html += "<h1>" + esc_title + "</h1>";
  html += "<p>" + esc_sub + "</p>";
  if (!esc_model.empty()) {
    html += "<div class=\"meta\">Model: " + esc_model + "</div>";
  }
  html += action_html;
  html += "</div></body></html>";
  return html;
}

}  // namespace

BrowseokayAiSidePanelView::BrowseokayAiSidePanelView(Profile* profile)
    : views::WebView(profile), profile_(profile) {
  SetVisible(true);
  SidePanelUtil::GetSidePanelContentProxy(this)->SetAvailable(true);
  set_allow_accelerators(true);
  SetPreferredSize(gfx::Size(kDefaultSidePanelWidth, 600));

  // Ensure the WebContents is created and observed for retry link clicks.
  GetWebContents();

  auto* manager = browseokay::BrowseokayHarnessManager::GetInstance();
  harness_observation_.Observe(manager);
  UpdateFromSnapshot(manager->GetSnapshot(profile_));
  manager->EnsureStarted(profile_);
}

BrowseokayAiSidePanelView::~BrowseokayAiSidePanelView() = default;

void BrowseokayAiSidePanelView::ViewHierarchyChanged(
    const views::ViewHierarchyChangedDetails& details) {
  views::WebView::ViewHierarchyChanged(details);
  if (details.is_add && details.child == this && web_contents()) {
    web_contents()->WasShown();
  }
}

void BrowseokayAiSidePanelView::DidStartNavigation(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle || !navigation_handle->IsInPrimaryMainFrame()) {
    return;
  }
  const GURL& url = navigation_handle->GetURL();
  if (url.SchemeIs("about") && url.ref() == "browseokay-retry") {
    loaded_url_ = GURL();
    showing_status_page_ = false;
    browseokay::BrowseokayHarnessManager::GetInstance()->Restart(profile_);
  }
}

void BrowseokayAiSidePanelView::OnHarnessStateChanged(
    Profile* profile,
    const browseokay::HarnessSnapshot& snapshot) {
  if (profile != profile_) {
    return;
  }
  UpdateFromSnapshot(snapshot);
}

void BrowseokayAiSidePanelView::UpdateFromSnapshot(
    const browseokay::HarnessSnapshot& snapshot) {
  if (snapshot.status == browseokay::HarnessStatus::kReady &&
      snapshot.url.is_valid()) {
    if (loaded_url_ != snapshot.url) {
      loaded_url_ = snapshot.url;
      showing_status_page_ = false;
      last_status_ = snapshot.status;
      LoadInitialURL(snapshot.url, views::WebView::HttpsUpgradePolicy::kNoUpgrade);
    }
    return;
  }

  loaded_url_ = GURL();
  if (showing_status_page_ && last_status_ == snapshot.status &&
      snapshot.status != browseokay::HarnessStatus::kError) {
    return;
  }
  last_status_ = snapshot.status;
  showing_status_page_ = true;

  switch (snapshot.status) {
    case browseokay::HarnessStatus::kInstalling:
      LoadStatusHtml(
          "正在安装 DeepSeek Harness 运行时",
          snapshot.message.empty()
              ? "首次启用正在下载 @deepseek-ai/dsh，完成后将自动打开界面。"
              : snapshot.message,
          snapshot.model_id, /*is_error=*/false);
      break;
    case browseokay::HarnessStatus::kError:
      LoadStatusHtml(
          "Browseokay AI 启动失败",
          snapshot.message.empty() ? "本地 Agent 运行时未能就绪。"
                                   : snapshot.message,
          snapshot.model_id, /*is_error=*/true);
      break;
    case browseokay::HarnessStatus::kIdle:
    case browseokay::HarnessStatus::kStarting:
    case browseokay::HarnessStatus::kReady:
      LoadStatusHtml(
          "正在启动 Browseokay AI",
          snapshot.message.empty() ? "正在初始化 DeepSeek Harness 工作区..."
                                   : snapshot.message,
          snapshot.model_id, /*is_error=*/false);
      break;
  }
}

void BrowseokayAiSidePanelView::LoadStatusHtml(const std::string& title,
                                               const std::string& subtitle,
                                               const std::string& model_id,
                                               bool is_error) {
  const std::string html =
      BuildStatusPageHtml(title, subtitle, model_id, is_error);
  const std::string encoded = base::Base64Encode(html);
  LoadInitialURL(GURL("data:text/html;charset=utf-8;base64," + encoded),
                 views::WebView::HttpsUpgradePolicy::kNoUpgrade);
}

BEGIN_METADATA(BrowseokayAiSidePanelView)
END_METADATA
