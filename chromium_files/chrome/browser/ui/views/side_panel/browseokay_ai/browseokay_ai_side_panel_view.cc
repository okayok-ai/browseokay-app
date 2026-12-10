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

std::string BuildStatusPageHtml(const std::string& title,
                                const std::string& subtitle,
                                const std::string& model_id,
                                bool is_error) {
  const std::string esc_title = base::EscapeForHTML(title);
  const std::string esc_sub = base::EscapeForHTML(subtitle);
  (void)model_id;

  std::string html =
      "<!doctype html><html><head><meta charset=\"utf-8\">"
      "<meta name=\"color-scheme\" content=\"light dark\">"
      "<style>"
      ":root{--bg:#ffffff;--surface:#f4f5f7;--shimmer:#e8eaef;--fg:#1f2329;"
      "--muted:#6e737d;--border:rgba(0,0,0,.08);--accent:#1a73e8;}"
      "@media(prefers-color-scheme:dark){"
      ":root{--bg:#141519;--surface:#1e2028;--shimmer:#2a2d38;--fg:#eef1f6;"
      "--muted:#9aa0ab;--border:rgba(255,255,255,.1);--accent:#8ab4f8;}}"
      "*{box-sizing:border-box}"
      "html,body{height:100%;margin:0;background:var(--bg);color:var(--fg);"
      "font-family:-apple-system,BlinkMacSystemFont,'PingFang SC',sans-serif;}"
      "@keyframes pulse{0%,100%{opacity:.55}50%{opacity:1}}"
      ".skeleton-shell{display:flex;flex-direction:column;height:100%;"
      "padding:14px 16px 16px;}"
      ".sk-header{display:flex;align-items:center;justify-content:space-between;"
      "padding-bottom:12px;border-bottom:1px solid var(--border);}"
      ".sk-bar{height:12px;border-radius:6px;background:var(--shimmer);"
      "animation:pulse 1.4s ease-in-out infinite;}"
      ".sk-body{flex:1;display:flex;flex-direction:column;justify-content:center;"
      "gap:14px;padding:12px 4px;}"
      ".sk-bubble{background:var(--surface);border-radius:14px;padding:14px 16px;"
      "display:flex;flex-direction:column;gap:9px;}"
      ".sk-status{text-align:center;font-size:12px;color:var(--muted);"
      "margin-top:8px;}"
      ".sk-composer{height:46px;border-radius:14px;background:var(--surface);"
      "border:1px solid var(--border);animation:pulse 1.4s ease-in-out infinite;}"
      ".err-shell{min-height:100vh;display:flex;flex-direction:column;"
      "align-items:center;justify-content:center;padding:28px;text-align:center;}"
      ".err-title{margin:0 0 8px;font-size:15px;font-weight:600;}"
      ".err-sub{margin:0 0 18px;font-size:12.5px;color:var(--muted);"
      "line-height:1.55;max-width:280px;}"
      ".btn{display:inline-flex;align-items:center;justify-content:center;"
      "padding:7px 18px;border-radius:999px;background:var(--accent);"
      "color:#fff;text-decoration:none;font-size:13px;font-weight:500;}"
      "</style></head><body>";

  if (is_error) {
    html += "<div class=\"err-shell\">";
    html += "<h1 class=\"err-title\">" + esc_title + "</h1>";
    if (!esc_sub.empty()) {
      html += "<p class=\"err-sub\">" + esc_sub + "</p>";
    }
    html += "<a class=\"btn\" href=\"about:blank#browseokay-retry\">&#x91CD;&#x8BD5;</a>";
    html += "</div></body></html>";
    return html;
  }

  html +=
      "<div class=\"skeleton-shell\">"
      "<div class=\"sk-header\">"
      "<div class=\"sk-bar\" style=\"width:96px;height:14px\"></div>"
      "<div class=\"sk-bar\" style=\"width:60px;height:20px;border-radius:999px\"></div>"
      "</div>"
      "<div class=\"sk-body\">"
      "<div class=\"sk-bubble\">"
      "<div class=\"sk-bar\" style=\"width:72%\"></div>"
      "<div class=\"sk-bar\" style=\"width:92%\"></div>"
      "<div class=\"sk-bar\" style=\"width:56%\"></div>"
      "</div>"
      "<div class=\"sk-status\">" +
      esc_sub +
      "</div>"
      "</div>"
      "<div class=\"sk-composer\"></div>"
      "</div></body></html>";
  return html;
}

}  // namespace

BrowseokayAiSidePanelView::BrowseokayAiSidePanelView(Profile* profile)
    : views::WebView(profile), profile_(profile) {
  SetVisible(true);
  SidePanelUtil::GetSidePanelContentProxy(this)->SetAvailable(true);
  set_allow_accelerators_deprecated(true);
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
          "Browseokay AI",
          snapshot.message.empty() ? "首次启用正在准备 AI 组件…"
                                   : snapshot.message,
          snapshot.model_id, /*is_error=*/false);
      break;
    case browseokay::HarnessStatus::kError:
      LoadStatusHtml(
          "无法连接到 Browseokay AI",
          snapshot.message.empty() ? "本地 AI 服务未响应，请点击下方重试。"
                                   : snapshot.message,
          snapshot.model_id, /*is_error=*/true);
      break;
    case browseokay::HarnessStatus::kIdle:
    case browseokay::HarnessStatus::kStarting:
    case browseokay::HarnessStatus::kReady:
      LoadStatusHtml(
          "Browseokay AI",
          snapshot.message.empty() ? "正在准备 Browseokay AI…"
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
