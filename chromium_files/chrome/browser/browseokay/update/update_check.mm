// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/update/update_check.h"

#import <AppKit/AppKit.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/apple/bundle_locations.h"
#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/values.h"
#include "base/version.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/common/chrome_switches.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "net/base/load_flags.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

// Sparkle feed uploaded as a GitHub Release asset named appcast.xml.
// sparkle:version in that file must equal CFBundleVersion.
constexpr char kAppcastUrl[] =
    "https://github.com/okayok-ai/browseokay-app/releases/latest/download/"
    "appcast.xml";

// Used when the appcast asset is not on the latest release yet.
constexpr char kGithubLatestApiUrl[] =
    "https://api.github.com/repos/okayok-ai/browseokay-app/releases/latest";

// Human install page. The Sparkle enclosure (app-only zip) is not opened.
constexpr char kReleasePageUrl[] =
    "https://github.com/okayok-ai/browseokay-app/releases/latest";

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_update_check", R"(
        semantics {
          sender: "Browseokay Update Check"
          description:
            "Asks GitHub Releases whether a newer Browseokay build exists. "
            "Sends no user data. Does not download or install the update."
          trigger: "Once, a few seconds after the browser starts."
          data: "None."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting: "This feature cannot be disabled by settings."
          policy_exception_justification: "Not implemented."
        })");

// Drop a single leading v so tag v0.1.0.2 compares as 0.1.0.2.
std::string_view StripTagPrefix(std::string_view version) {
  if (!version.empty() && (version.front() == 'v' || version.front() == 'V')) {
    version.remove_prefix(1);
  }
  return version;
}

std::string TrimCopy(std::string_view in) {
  while (!in.empty() &&
         base::IsAsciiWhitespace(in.front())) {
    in.remove_prefix(1);
  }
  while (!in.empty() && base::IsAsciiWhitespace(in.back())) {
    in.remove_suffix(1);
  }
  return std::string(in);
}

// True when `remote` is a newer dotted numeric version than `current`.
bool IsNewerVersion(std::string_view current, std::string_view remote) {
  const base::Version current_version(current);
  const base::Version remote_version(StripTagPrefix(remote));
  if (!current_version.IsValid() || !remote_version.IsValid()) {
    return false;
  }
  return remote_version.CompareTo(current_version) > 0;
}

// Text of the first <tag>...</tag> element. `tag` may contain a colon.
std::optional<std::string> ElementText(std::string_view xml,
                                       std::string_view tag) {
  const std::string open = "<" + std::string(tag) + ">";
  const std::string close = "</" + std::string(tag) + ">";
  const size_t start = xml.find(open);
  if (start == std::string_view::npos) {
    return std::nullopt;
  }
  const size_t text = start + open.size();
  const size_t end = xml.find(close, text);
  if (end == std::string_view::npos) {
    return std::nullopt;
  }
  std::string value = TrimCopy(xml.substr(text, end - text));
  if (value.empty()) {
    return std::nullopt;
  }
  return value;
}

// sparkle:version element, or the same attribute on <enclosure>.
std::optional<std::string> SparkleVersion(std::string_view xml) {
  if (auto element = ElementText(xml, "sparkle:version")) {
    return element;
  }
  constexpr std::string_view key = "sparkle:version=\"";
  const size_t pos = xml.find(key);
  if (pos == std::string_view::npos) {
    return std::nullopt;
  }
  const size_t begin = pos + key.size();
  const size_t end = xml.find('"', begin);
  if (end == std::string_view::npos) {
    return std::nullopt;
  }
  std::string value = TrimCopy(xml.substr(begin, end - begin));
  if (value.empty()) {
    return std::nullopt;
  }
  return value;
}

bool IsHttpsUrl(std::string_view url) {
  const GURL gurl(url);
  return gurl.is_valid() && gurl.SchemeIs("https");
}

// Portable DMGs are not update packages. Sparkle can only replace one
// self-contained .app, which is the out/Dist zip, not the sibling-dylib layout.
bool IsPortableUrl(std::string_view url) {
  return base::ToLowerASCII(url).find("portable") != std::string::npos;
}

std::optional<std::string> FindDmgUrl(std::string_view body) {
  size_t pos = 0;
  while (pos < body.size()) {
    const size_t https = body.find("https://", pos);
    if (https == std::string_view::npos) {
      return std::nullopt;
    }
    const size_t end = body.find_first_of("\"' <>)\n\r", https);
    const size_t stop = end == std::string_view::npos ? body.size() : end;
    std::string url = TrimCopy(body.substr(https, stop - https));
    while (!url.empty() && (url.back() == '.' || url.back() == ',')) {
      url.pop_back();
    }
    if (IsHttpsUrl(url) && !IsPortableUrl(url) &&
        (url.ends_with(".dmg") || url.find(".dmg?") != std::string::npos)) {
      return url;
    }
    pos = stop;
  }
  return std::nullopt;
}

std::string CurrentBundleVersion() {
  NSString* value = [base::apple::OuterBundle()
      objectForInfoDictionaryKey:@"CFBundleVersion"];
  if (![value isKindOfClass:[NSString class]] || value.length == 0) {
    return {};
  }
  return std::string(value.UTF8String);
}

void MarkUpdateAvailable(const std::string& remote_version, bool prompted) {
  PrefService* prefs =
      g_browser_process ? g_browser_process->local_state() : nullptr;
  if (!prefs) {
    return;
  }
  prefs->SetBoolean(kUpdateAvailablePref, true);
  if (prompted) {
    prefs->SetString(kUpdatePromptedVersionPref, remote_version);
  }
}

bool AlreadyPrompted(const std::string& remote_version) {
  PrefService* prefs =
      g_browser_process ? g_browser_process->local_state() : nullptr;
  if (!prefs) {
    return false;
  }
  return prefs->GetString(kUpdatePromptedVersionPref) == remote_version;
}

// Opens `download_url` in the user's browser. Does not download the Sparkle
// zip and does not replace this process's bundle.
void PromptDownload(const std::string& current,
                    const std::string& remote,
                    const std::string& download_url) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!IsHttpsUrl(download_url) || IsPortableUrl(download_url)) {
    return;
  }
  MarkUpdateAvailable(remote, false);
  if (AlreadyPrompted(remote)) {
    return;
  }
  @autoreleasepool {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Browseokay 有新版本";
    alert.informativeText = [NSString
        stringWithFormat:
            @"当前版本 %@，最新版本 %@。\n请下载已公证的 DMG 手动安装。不会下载更新包，也不会替换正在运行的 Browseokay。",
            @(current.c_str()), @(remote.c_str())];
    [alert addButtonWithTitle:@"下载"];
    [alert addButtonWithTitle:@"稍后"];
    const NSModalResponse response = [alert runModal];
    MarkUpdateAvailable(remote, true);
    if (response != NSAlertFirstButtonReturn) {
      return;
    }
    NSURL* url = [NSURL URLWithString:@(download_url.c_str())];
    if (!url) {
      return;
    }
    [[NSWorkspace sharedWorkspace]
                  openURL:url
            configuration:[NSWorkspaceOpenConfiguration configuration]
        completionHandler:nil];
  }
}

void Fetch(std::string_view url,
           std::string_view accept,
           base::OnceCallback<void(std::optional<std::string>)> done) {
  if (!g_browser_process || !g_browser_process->shared_url_loader_factory()) {
    std::move(done).Run(std::nullopt);
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(url);
  if (!request->url.is_valid() || !request->url.SchemeIs("https")) {
    std::move(done).Run(std::nullopt);
    return;
  }
  request->load_flags = net::LOAD_DISABLE_CACHE | net::LOAD_BYPASS_CACHE;
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->priority = net::IDLE;
  request->headers.SetHeader(net::HttpRequestHeaders::kUserAgent, "Browseokay");
  request->headers.SetHeader(net::HttpRequestHeaders::kAccept, accept);

  scoped_refptr<network::SharedURLLoaderFactory> factory =
      g_browser_process->shared_url_loader_factory();
  auto loader =
      network::SimpleURLLoader::Create(std::move(request), kTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(20));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(
          [](std::unique_ptr<network::SimpleURLLoader> loader,
             base::OnceCallback<void(std::optional<std::string>)> done,
             std::optional<std::string> body) {
            std::move(done).Run(std::move(body));
          },
          std::move(loader), std::move(done)),
      512 * 1024);
}

std::optional<std::string> ReleaseVersionFromApi(const base::DictValue& json) {
  const std::string* tag = json.FindString("tag_name");
  if (!tag) {
    return std::nullopt;
  }
  std::string version = TrimCopy(StripTagPrefix(*tag));
  if (version.empty()) {
    return std::nullopt;
  }
  return version;
}

std::string DownloadUrlFromApi(const base::DictValue& json) {
  if (const base::ListValue* assets = json.FindList("assets")) {
    for (const base::Value& asset : *assets) {
      if (!asset.is_dict()) {
        continue;
      }
      const std::string* name = asset.GetDict().FindString("name");
      const std::string* url =
          asset.GetDict().FindString("browser_download_url");
      if (!name || !url || IsPortableUrl(*name) || IsPortableUrl(*url)) {
        continue;
      }
      if (!name->ends_with(".dmg") || !IsHttpsUrl(*url)) {
        continue;
      }
      return *url;
    }
  }
  if (const std::string* page = json.FindString("html_url");
      page && IsHttpsUrl(*page)) {
    return *page;
  }
  return kReleasePageUrl;
}

void OnGithubApi(std::string current, std::optional<std::string> body) {
  if (!body) {
    return;
  }
  std::optional<base::DictValue> json =
      base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!json) {
    return;
  }
  std::optional<std::string> remote = ReleaseVersionFromApi(*json);
  if (!remote || !IsNewerVersion(current, *remote)) {
    return;
  }
  PromptDownload(current, *remote, DownloadUrlFromApi(*json));
}

void OnAppcast(std::string current, std::optional<std::string> body) {
  if (body) {
    if (std::optional<std::string> remote = SparkleVersion(*body)) {
      if (!IsNewerVersion(current, *remote)) {
        return;
      }
      std::string download = kReleasePageUrl;
      if (std::optional<std::string> dmg = FindDmgUrl(*body)) {
        download = *dmg;
      }
      PromptDownload(current, *remote, download);
      return;
    }
  }
  // No usable appcast on this release yet. The tag is compared to
  // CFBundleVersion the same way sparkle:version will be.
  Fetch(kGithubLatestApiUrl, "application/vnd.github+json",
        base::BindOnce(&OnGithubApi, std::move(current)));
}

void CheckForUpdate() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!g_browser_process || !g_browser_process->local_state()) {
    return;
  }
  const std::string current = CurrentBundleVersion();
  if (current.empty()) {
    LOG(ERROR) << "browseokay update: CFBundleVersion is empty";
    return;
  }
  Fetch(kAppcastUrl, "application/xml, text/xml, */*",
        base::BindOnce(&OnAppcast, current));
}

}  // namespace

void StartUpdateCheck() {
#if !BUILDFLAG(IS_MAC)
  return;
#else
  // E2E passes this switch. A modal alert would block that run.
  if (base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kBrowseokayEnableAgentChannel)) {
    return;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&CheckForUpdate), base::Seconds(8));
#endif
}

}  // namespace browseokay
