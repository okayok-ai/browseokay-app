// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/update/update_check.h"

#import <AppKit/AppKit.h>
#include <unistd.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/apple/bundle_locations.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "base/version.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/ui/migrate_dialog.h"
#include "chrome/browser/profiles/profile_manager.h"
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

// Minimal Objective-C protocol mirror of Sparkle 2's public API so
// Sparkle.framework can be dynamically loaded from
// Contents/Frameworks/Sparkle.framework without vendoring third-party headers
// into the Chromium tree.
@protocol BrowseokaySPUUpdater <NSObject>
@property(nonatomic, readonly) BOOL canCheckForUpdates;
@property(nonatomic) BOOL automaticallyChecksForUpdates;
@property(nonatomic) BOOL automaticallyDownloadsUpdates;
- (void)checkForUpdatesInBackground;
@end

@protocol BrowseokaySPUStandardUpdaterController <NSObject>
@property(nonatomic, readonly) id<BrowseokaySPUUpdater> updater;
- (instancetype)initWithStartingUpdater:(BOOL)startUpdater
                        updaterDelegate:(id)updaterDelegate
                     userDriverDelegate:(id)userDriverDelegate;
- (void)checkForUpdates:(id)sender;
@end

namespace browseokay {
namespace {
void NotifyActiveStatusCallbacks(UpdateCheckState state,
                                 const std::string& version);
}  // namespace
}  // namespace browseokay

@interface BrowseokaySparkleDelegate : NSObject
- (void)updater:(id)updater didFindValidUpdate:(id)item;
- (void)updaterDidNotFindUpdate:(id)updater;
- (void)updaterDidNotFindUpdate:(id)updater error:(NSError*)error;
- (void)updater:(id)updater
    willInstallUpdateOnQuit:(id)item
    immediateInstallationBlock:(void (^)(void))installationHandler;
- (void)updater:(id)updater didFinishUpdateCycleForUpdateCheck:(NSInteger)check
          error:(NSError*)error;
- (void)updaterWillRelaunchApplication:(id)updater;
- (void)checkForUpdatesFromMenu:(id)sender;
@end

@implementation BrowseokaySparkleDelegate {
  std::string _latestFoundVersion;
}

- (void)updater:(id)updater didFindValidUpdate:(id)item {
  std::string version;
  @try {
    id v = [item valueForKey:@"displayVersionString"];
    if (![v isKindOfClass:[NSString class]] || [(NSString*)v length] == 0) {
      v = [item valueForKey:@"versionString"];
    }
    if ([v isKindOfClass:[NSString class]]) {
      version = base::SysNSStringToUTF8((NSString*)v);
    }
  } @catch (NSException*) {
  }
  _latestFoundVersion = version;
  LOG(INFO) << "browseokay update: Sparkle found update " << version;
  if (PrefService* prefs =
          g_browser_process ? g_browser_process->local_state() : nullptr) {
    prefs->SetBoolean(browseokay::kUpdateAvailablePref, true);
  }
}

- (void)updaterDidNotFindUpdate:(id)updater {
  _latestFoundVersion.clear();
  if (PrefService* prefs =
          g_browser_process ? g_browser_process->local_state() : nullptr) {
    prefs->SetBoolean(browseokay::kUpdateAvailablePref, false);
  }
  browseokay::NotifyActiveStatusCallbacks(
      browseokay::UpdateCheckState::kUpToDate,
      browseokay::GetProductVersionString());
}

- (void)updaterDidNotFindUpdate:(id)updater error:(NSError*)error {
  if (error) {
    VLOG(1) << "browseokay update: Sparkle did not find update ("
            << base::SysNSStringToUTF8(error.localizedDescription) << ")";
  }
  [self updaterDidNotFindUpdate:updater];
}

- (void)updater:(id)updater
    willInstallUpdateOnQuit:(id)item
    immediateInstallationBlock:(void (^)(void))installationHandler {
  LOG(INFO) << "browseokay update: Sparkle staged update ready for relaunch";
  browseokay::NotifyActiveStatusCallbacks(
      browseokay::UpdateCheckState::kReadyToRelaunch, _latestFoundVersion);
}

- (void)updater:(id)updater
    didFinishUpdateCycleForUpdateCheck:(NSInteger)check
                                 error:(NSError*)error {
  if (error) {
    LOG(WARNING) << "browseokay update: Sparkle cycle finished with error: "
                 << base::SysNSStringToUTF8(error.localizedDescription);
    browseokay::NotifyActiveStatusCallbacks(
        browseokay::UpdateCheckState::kFailed, "");
  }
}

- (void)updaterWillRelaunchApplication:(id)updater {
  LOG(INFO) << "browseokay update: Sparkle installing update and relaunching";
}

- (void)checkForUpdatesFromMenu:(id)sender {
  browseokay::CheckForUpdatesNow();
}

@end

namespace browseokay {
namespace {

std::vector<UpdateStatusCallback>& ActiveStatusCallbacks() {
  static base::NoDestructor<std::vector<UpdateStatusCallback>> callbacks;
  return *callbacks;
}

void NotifyActiveStatusCallbacks(UpdateCheckState state,
                                 const std::string& version) {
  std::vector<UpdateStatusCallback> copy = ActiveStatusCallbacks();
  for (const auto& cb : copy) {
    if (cb) {
      cb.Run(state, version);
    }
  }
  if (state == UpdateCheckState::kUpToDate ||
      state == UpdateCheckState::kReadyToRelaunch ||
      state == UpdateCheckState::kFailed) {
    ActiveStatusCallbacks().clear();
  }
}

// Sparkle feed uploaded as a GitHub Release asset named appcast.xml.
// sparkle:version in that file must equal CFBundleVersion.
constexpr char kAppcastUrl[] =
    "https://github.com/okayok-ai/browseokay-app/releases/latest/download/"
    "appcast.xml";

// Used when the appcast asset is not on the latest release yet.
constexpr char kGithubLatestApiUrl[] =
    "https://api.github.com/repos/okayok-ai/browseokay-app/releases/latest";

// Human install page used only by the non-Sparkle fallback.
constexpr char kReleasePageUrl[] =
    "https://github.com/okayok-ai/browseokay-app/releases/latest";

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_update_check", R"(
        semantics {
          sender: "Browseokay Update Check"
          description:
            "Asks GitHub Releases whether a newer Browseokay build exists "
            "when Sparkle.framework is unavailable."
          trigger: "Once, a few seconds after the browser starts."
          data: "None."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting: "This feature cannot be disabled by settings."
          policy_exception_justification: "Not implemented."
        })");

// Process-lifetime Sparkle 2 controller and delegate (controller holds its
// delegate weakly, so both must remain retained for the process lifetime).
id<BrowseokaySPUStandardUpdaterController> g_sparkle_controller = nil;
BrowseokaySparkleDelegate* g_sparkle_delegate = nil;
bool g_update_check_scheduled = false;
bool g_menu_item_installed = false;

constexpr NSInteger kCheckForUpdatesMenuTag = 34099;

void EnsureSparkleDelegate() {
  if (!g_sparkle_delegate) {
    g_sparkle_delegate = [[BrowseokaySparkleDelegate alloc] init];
  }
}

void InstallCheckForUpdatesMenuItem() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (g_menu_item_installed) {
    return;
  }
  @autoreleasepool {
    NSMenu* main_menu = NSApp.mainMenu;
    if (!main_menu || main_menu.numberOfItems == 0) {
      return;
    }
    NSMenu* app_menu = [main_menu itemAtIndex:0].submenu;
    if (!app_menu) {
      return;
    }
    if ([app_menu itemWithTag:kCheckForUpdatesMenuTag] != nil) {
      g_menu_item_installed = true;
      return;
    }
    EnsureSparkleDelegate();
    NSString* lang = NSLocale.preferredLanguages.firstObject ?: @"en";
    NSString* title =
        [lang hasPrefix:@"zh"] ? @"检查更新…" : @"Check for Updates…";
    NSMenuItem* item = [[NSMenuItem alloc]
        initWithTitle:title
               action:@selector(checkForUpdatesFromMenu:)
        keyEquivalent:@""];
    item.target = g_sparkle_delegate;
    item.tag = kCheckForUpdatesMenuTag;
    const NSInteger insert_index = app_menu.numberOfItems > 0 ? 1 : 0;
    [app_menu insertItem:item atIndex:insert_index];
    g_menu_item_installed = true;
  }
}

void UpdateOneCliSymlink(const base::FilePath& link_path,
                         const base::FilePath& target_path) {
  base::FilePath existing_target;
  if (base::ReadSymbolicLink(link_path, &existing_target)) {
    if (existing_target == target_path) {
      return;
    }
    const base::FilePath resolved_existing =
        existing_target.IsAbsolute()
            ? existing_target
            : link_path.DirName().Append(existing_target);
    // Only overwrite symlinks that are broken or already belong to Browseokay.
    const bool points_to_browseokay =
        existing_target.value().find("Browseokay.app") != std::string::npos ||
        existing_target.value().find("browseokay-agent") != std::string::npos;
    if (!points_to_browseokay && base::PathExists(resolved_existing)) {
      return;
    }
    unlink(link_path.value().c_str());
  } else if (base::PathExists(link_path)) {
    // Never clobber an unrelated regular file or directory.
    return;
  }
  if (symlink(target_path.value().c_str(), link_path.value().c_str()) != 0) {
    VLOG(1) << "browseokay cli: failed to create symlink " << link_path;
  }
}

void EnsureBrowseokayCliSymlinksOnBackground(base::FilePath bundle_path) {
  const base::FilePath helper_path =
      bundle_path.Append("Contents/Helpers/browseokay-agent/browseokay");
  if (!base::PathExists(helper_path)) {
    return;
  }
  base::FilePath home_dir;
  if (!base::PathService::Get(base::DIR_HOME, &home_dir) || home_dir.empty()) {
    return;
  }
  const base::FilePath bin_dir = home_dir.Append(".local/bin");
  if (!base::CreateDirectory(bin_dir)) {
    return;
  }
  UpdateOneCliSymlink(bin_dir.Append("browseokay"), helper_path);
}

void ScheduleRegisterBrowseokayCli() {
  @autoreleasepool {
    NSString* bundle_ns = base::apple::OuterBundle().bundlePath;
    if (!bundle_ns || bundle_ns.length == 0) {
      return;
    }
    const base::FilePath bundle_path(base::SysNSStringToUTF8(bundle_ns));
    base::ThreadPool::PostTask(
        FROM_HERE,
        {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
         base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
        base::BindOnce(&EnsureBrowseokayCliSymlinksOnBackground, bundle_path));
  }
}

bool TryStartSparkleUpdater() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (g_sparkle_controller != nil) {
    return true;
  }
  @autoreleasepool {
    NSBundle* outer_bundle = base::apple::OuterBundle();
    NSURL* frameworks_url = outer_bundle.privateFrameworksURL;
    if (!frameworks_url) {
      return false;
    }
    NSURL* sparkle_url =
        [frameworks_url URLByAppendingPathComponent:@"Sparkle.framework"];
    NSBundle* sparkle_bundle = [NSBundle bundleWithURL:sparkle_url];
    if (!sparkle_bundle) {
      VLOG(1) << "browseokay update: Sparkle.framework not present at "
              << base::SysNSStringToUTF8(sparkle_url.path);
      return false;
    }
    NSError* load_error = nil;
    if (!sparkle_bundle.loaded &&
        ![sparkle_bundle loadAndReturnError:&load_error]) {
      LOG(WARNING) << "browseokay update: failed to load Sparkle.framework: "
                   << (load_error ? base::SysNSStringToUTF8(
                                        load_error.localizedDescription)
                                  : "unknown error");
      return false;
    }
    Class controller_class = NSClassFromString(@"SPUStandardUpdaterController");
    if (!controller_class) {
      LOG(WARNING) << "browseokay update: SPUStandardUpdaterController missing";
      return false;
    }
    EnsureSparkleDelegate();
    id<BrowseokaySPUStandardUpdaterController> controller =
        [[controller_class alloc] initWithStartingUpdater:YES
                                          updaterDelegate:g_sparkle_delegate
                                       userDriverDelegate:nil];
    if (!controller) {
      LOG(WARNING) << "browseokay update: failed to init Sparkle controller";
      return false;
    }
    g_sparkle_controller = controller;
    LOG(INFO) << "browseokay update: Sparkle 2 updater started";
    return true;
  }
}

// Drop a single leading v so tag v0.1.0.2 compares as 0.1.0.2.
std::string_view StripTagPrefix(std::string_view version) {
  if (!version.empty() && (version.front() == 'v' || version.front() == 'V')) {
    version.remove_prefix(1);
  }
  return version;
}

std::string TrimCopy(std::string_view in) {
  while (!in.empty() && base::IsAsciiWhitespace(in.front())) {
    in.remove_prefix(1);
  }
  while (!in.empty() && base::IsAsciiWhitespace(in.back())) {
    in.remove_suffix(1);
  }
  return std::string(in);
}

bool IsNewerVersion(std::string_view current, std::string_view remote) {
  const base::Version current_version(current);
  const base::Version remote_version(StripTagPrefix(remote));
  if (!current_version.IsValid() || !remote_version.IsValid()) {
    return false;
  }
  return remote_version.CompareTo(current_version) > 0;
}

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

void PromptDownload(const std::string& current,
                    const std::string& remote,
                    const std::string& download_url,
                    bool user_initiated) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!IsHttpsUrl(download_url) || IsPortableUrl(download_url)) {
    return;
  }
  MarkUpdateAvailable(remote, false);
  if (!user_initiated && AlreadyPrompted(remote)) {
    return;
  }
  @autoreleasepool {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Browseokay 有新版本";
    alert.informativeText = [NSString
        stringWithFormat:
            @"当前版本 %@，最新版本 %@。\n请下载最新版本安装包进行更新。",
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

void ShowUpToDateAlert(const std::string& current) {
  @autoreleasepool {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Browseokay 已是最新版本";
    alert.informativeText =
        [NSString stringWithFormat:@"当前版本 %@ 已是最新。", @(current.c_str())];
    [alert addButtonWithTitle:@"好"];
    [alert runModal];
  }
}

void OnGithubApi(std::string current,
                 bool user_initiated,
                 std::optional<std::string> body) {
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
    if (user_initiated) {
      ShowUpToDateAlert(current);
    }
    return;
  }
  PromptDownload(current, *remote, DownloadUrlFromApi(*json), user_initiated);
}

void OnAppcast(std::string current,
               bool user_initiated,
               std::optional<std::string> body) {
  if (body) {
    if (std::optional<std::string> remote = SparkleVersion(*body)) {
      if (!IsNewerVersion(current, *remote)) {
        if (user_initiated) {
          ShowUpToDateAlert(current);
        }
        return;
      }
      std::string download = kReleasePageUrl;
      if (std::optional<std::string> dmg = FindDmgUrl(*body)) {
        download = *dmg;
      }
      PromptDownload(current, *remote, download, user_initiated);
      return;
    }
  }
  Fetch(kGithubLatestApiUrl, "application/vnd.github+json",
        base::BindOnce(&OnGithubApi, std::move(current), user_initiated));
}

void FallbackCheckForUpdate(bool user_initiated) {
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
        base::BindOnce(&OnAppcast, current, user_initiated));
}

void OnGithubApiStatus(std::string current,
                       UpdateStatusCallback callback,
                       std::optional<std::string> body) {
  if (!body) {
    callback.Run(UpdateCheckState::kFailed, "");
    return;
  }
  std::optional<base::DictValue> json =
      base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!json) {
    callback.Run(UpdateCheckState::kFailed, "");
    return;
  }
  std::optional<std::string> remote = ReleaseVersionFromApi(*json);
  if (!remote) {
    callback.Run(UpdateCheckState::kFailed, "");
    return;
  }
  if (IsNewerVersion(current, *remote)) {
    MarkUpdateAvailable(*remote, /*prompted=*/false);
    if (TryStartSparkleUpdater() && g_sparkle_controller &&
        g_sparkle_controller.updater) {
      ActiveStatusCallbacks().push_back(callback);
      callback.Run(UpdateCheckState::kUpdateAvailable, *remote);
      [g_sparkle_controller.updater checkForUpdatesInBackground];
    } else {
      callback.Run(UpdateCheckState::kFailed, *remote);
    }
    return;
  }
  if (PrefService* prefs =
          g_browser_process ? g_browser_process->local_state() : nullptr) {
    prefs->SetBoolean(kUpdateAvailablePref, false);
  }
  callback.Run(UpdateCheckState::kUpToDate, current);
}

void OnAppcastStatus(std::string current,
                     UpdateStatusCallback callback,
                     std::optional<std::string> body) {
  if (body) {
    if (std::optional<std::string> remote = SparkleVersion(*body)) {
      if (IsNewerVersion(current, *remote)) {
        MarkUpdateAvailable(*remote, /*prompted=*/false);
        if (TryStartSparkleUpdater() && g_sparkle_controller &&
            g_sparkle_controller.updater) {
          ActiveStatusCallbacks().push_back(callback);
          callback.Run(UpdateCheckState::kUpdateAvailable, *remote);
          [g_sparkle_controller.updater checkForUpdatesInBackground];
        } else {
          callback.Run(UpdateCheckState::kFailed, *remote);
        }
        return;
      }
      if (PrefService* prefs =
              g_browser_process ? g_browser_process->local_state() : nullptr) {
        prefs->SetBoolean(kUpdateAvailablePref, false);
      }
      callback.Run(UpdateCheckState::kUpToDate, current);
      return;
    }
  }
  Fetch(kGithubLatestApiUrl, "application/vnd.github+json",
        base::BindOnce(&OnGithubApiStatus, std::move(current),
                       std::move(callback)));
}

void MaybeOpenOnboardingOnUI() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kNoFirstRun)) {
    return;
  }
  if (OnboardingCompleted()) {
    return;
  }
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    return;
  }
  Profile* profile =
      g_browser_process->profile_manager()->GetLastUsedProfileIfLoaded();
  if (!profile) {
    return;
  }
  SetOnboardingCompleted(true);
  ShowMigrateDialog(profile, "onboarding");
}

void StartUpdaterOnUI() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  InstallCheckForUpdatesMenuItem();
  ScheduleRegisterBrowseokayCli();
  if (TryStartSparkleUpdater()) {
    return;
  }
  FallbackCheckForUpdate(/*user_initiated=*/false);
}

}  // namespace

void StartUpdateCheck() {
#if !BUILDFLAG(IS_MAC)
  return;
#else
  if (g_update_check_scheduled) {
    return;
  }
  // E2E passes this switch. Update UI / network checks must not interfere.
  if (base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kBrowseokayEnableAgentChannel)) {
    return;
  }
  g_update_check_scheduled = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&MaybeOpenOnboardingOnUI),
      base::Milliseconds(900));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&StartUpdaterOnUI), base::Seconds(5));
#endif
}

void CheckForUpdatesNow() {
#if !BUILDFLAG(IS_MAC)
  return;
#else
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (TryStartSparkleUpdater() && g_sparkle_controller) {
    [g_sparkle_controller checkForUpdates:nil];
    return;
  }
  FallbackCheckForUpdate(/*user_initiated=*/true);
#endif
}

bool IsSparkleUpdaterActive() {
#if !BUILDFLAG(IS_MAC)
  return false;
#else
  return g_sparkle_controller != nil;
#endif
}

std::string GetProductVersionString() {
#if !BUILDFLAG(IS_MAC)
  return {};
#else
  @autoreleasepool {
    NSString* short_ver = [base::apple::OuterBundle()
        objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
    if ([short_ver isKindOfClass:[NSString class]] && short_ver.length > 0) {
      return TrimCopy(base::SysNSStringToUTF8(short_ver));
    }
    return TrimCopy(CurrentBundleVersion());
  }
#endif
}

void CheckForUpdateStatus(UpdateStatusCallback callback) {
#if !BUILDFLAG(IS_MAC)
  callback.Run(UpdateCheckState::kUpToDate, "");
#else
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  callback.Run(UpdateCheckState::kChecking, "");
  const std::string current = CurrentBundleVersion();
  if (current.empty()) {
    callback.Run(UpdateCheckState::kUpToDate, "");
    return;
  }
  Fetch(kAppcastUrl, "application/xml, text/xml, */*",
        base::BindOnce(&OnAppcastStatus, current, std::move(callback)));
#endif
}

}  // namespace browseokay
