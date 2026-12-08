// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/update/update_check.h"

#import <AppKit/AppKit.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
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
- (void)installCliFromMenu:(id)sender;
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

- (void)installCliFromMenu:(id)sender {
  const bool is_zh =
      [(NSLocale.preferredLanguages.firstObject ?: @"en") hasPrefix:@"zh"];
  const browseokay::CliInstallStatus status =
      browseokay::GetCliInstallStatus();
  if (status.installed) {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.alertStyle = NSAlertStyleInformational;
    alert.messageText = is_zh ? @"“browseokay” 命令行工具已安装"
                              : @"\"browseokay\" command already installed";
    alert.informativeText =
        [NSString stringWithFormat:
                      is_zh
                          ? @"已链接至 %s\n可在任意终端或 AI Agent 中直接运行 "
                            @"browseokay。"
                          : @"Linked at %s\nYou can run \"browseokay\" from "
                            @"any terminal or AI agent.",
                      status.link_path.c_str()];
    [alert addButtonWithTitle:is_zh ? @"好" : @"OK"];
    [alert runModal];
    return;
  }

  browseokay::InstallCliInPath(base::BindOnce(
      [](bool zh, browseokay::CliInstallResult result) {
        if (result.canceled) {
          return;
        }
        NSAlert* alert = [[NSAlert alloc] init];
        if (result.ok) {
          alert.alertStyle = NSAlertStyleInformational;
          alert.messageText = zh ? @"已安装 “browseokay” 命令行工具"
                                 : @"\"browseokay\" Command Installed";
          alert.informativeText = [NSString
              stringWithFormat:
                  zh ? @"已安装到 %s\n现在可以在任意终端或 AI Agent 中直接运行 "
                       @"browseokay。"
                     : @"Installed at %s\nYou can now run \"browseokay\" from "
                       @"any terminal or AI agent.",
                  result.link_path.c_str()];
        } else {
          alert.alertStyle = NSAlertStyleWarning;
          alert.messageText = zh ? @"无法安装命令行工具"
                                 : @"Failed to Install Command-Line Tool";
          alert.informativeText =
              base::SysUTF8ToNSString(result.error.empty()
                                          ? (zh ? "发生未知错误。"
                                                : "An unknown error occurred.")
                                          : result.error);
        }
        [alert addButtonWithTitle:zh ? @"好" : @"OK"];
        [alert runModal];
      },
      is_zh));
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
constexpr NSInteger kInstallCliMenuTag = 34100;
constexpr char kSystemCliPath[] = "/usr/local/bin/browseokay";
constexpr char kSystemCliDir[] = "/usr/local/bin";
constexpr char kHelperRelPath[] = "Contents/Helpers/browseokay-agent/browseokay";
constexpr char kApplicationsHelperPath[] =
    "/Applications/Browseokay.app/Contents/Helpers/browseokay-agent/"
    "browseokay";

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
    EnsureSparkleDelegate();
    NSString* lang = NSLocale.preferredLanguages.firstObject ?: @"en";
    const bool is_zh = [lang hasPrefix:@"zh"];
    NSInteger insert_index = app_menu.numberOfItems > 0 ? 1 : 0;

    if ([app_menu itemWithTag:kCheckForUpdatesMenuTag] == nil) {
      NSString* title = is_zh ? @"检查更新…" : @"Check for Updates…";
      NSMenuItem* item = [[NSMenuItem alloc]
          initWithTitle:title
                 action:@selector(checkForUpdatesFromMenu:)
          keyEquivalent:@""];
      item.target = g_sparkle_delegate;
      item.tag = kCheckForUpdatesMenuTag;
      [app_menu insertItem:item atIndex:insert_index];
      ++insert_index;
    } else {
      const NSInteger existing = [app_menu indexOfItemWithTag:kCheckForUpdatesMenuTag];
      if (existing >= 0) {
        insert_index = existing + 1;
      }
    }

    if ([app_menu itemWithTag:kInstallCliMenuTag] == nil) {
      NSString* cli_title =
          is_zh ? @"安装“browseokay”命令行工具…"
                : @"Install 'browseokay' Command in PATH…";
      NSMenuItem* cli_item = [[NSMenuItem alloc]
          initWithTitle:cli_title
                 action:@selector(installCliFromMenu:)
          keyEquivalent:@""];
      cli_item.target = g_sparkle_delegate;
      cli_item.tag = kInstallCliMenuTag;
      [app_menu insertItem:cli_item atIndex:insert_index];
    }

    g_menu_item_installed = true;
  }
}

base::FilePath CurrentOuterBundlePath() {
  @autoreleasepool {
    NSString* bundle_ns = base::apple::OuterBundle().bundlePath;
    if (!bundle_ns || bundle_ns.length == 0) {
      return base::FilePath();
    }
    return base::FilePath(base::SysNSStringToUTF8(bundle_ns));
  }
}

bool IsBrowseokayCliTarget(std::string_view target) {
  return target.find("Browseokay.app") != std::string_view::npos ||
         target.find("browseokay-agent") != std::string_view::npos;
}

bool ReadSymlinkTargetRaw(const char* path, std::string* target_out) {
  std::array<char, PATH_MAX> buf;
  const ssize_t len = readlink(path, buf.data(), buf.size());
  if (len <= 0) {
    return false;
  }
  *target_out = std::string(buf.data(), static_cast<size_t>(len));
  return true;
}

base::FilePath ResolveHelperPathForCliInstall(
    const base::FilePath& bundle_path) {
  if (bundle_path.empty()) {
    return base::FilePath();
  }
  if (bundle_path.value().starts_with("/Volumes/")) {
    if (access(kApplicationsHelperPath, F_OK) == 0) {
      return base::FilePath(kApplicationsHelperPath);
    }
    return base::FilePath();
  }
  return bundle_path.Append(kHelperRelPath);
}

CliInstallStatus InspectCliInstallStatus(const base::FilePath& bundle_path) {
  CliInstallStatus status;
  status.link_path = kSystemCliPath;
  const base::FilePath expected_target =
      ResolveHelperPathForCliInstall(bundle_path);
  if (!expected_target.empty()) {
    status.target_path = expected_target.value();
  }

  struct stat st;
  if (lstat(kSystemCliPath, &st) != 0) {
    return status;
  }
  if (!S_ISLNK(st.st_mode)) {
    return status;
  }
  std::string existing_target;
  if (!ReadSymlinkTargetRaw(kSystemCliPath, &existing_target)) {
    return status;
  }
  if (!expected_target.empty() && existing_target == expected_target.value() &&
      access(kSystemCliPath, X_OK) == 0) {
    status.installed = true;
    status.target_path = existing_target;
    return status;
  }
  if (IsBrowseokayCliTarget(existing_target)) {
    status.needs_update = true;
    status.target_path = existing_target;
  }
  return status;
}

bool TryCreateSystemSymlinkUnprivileged(const base::FilePath& target_path,
                                        bool is_zh,
                                        std::string* error_out,
                                        bool* permission_denied_out) {
  *permission_denied_out = false;
  struct stat st;
  const bool link_exists = (lstat(kSystemCliPath, &st) == 0);
  if (link_exists) {
    if (!S_ISLNK(st.st_mode)) {
      *error_out = is_zh
                       ? "已存在非符号链接文件 /usr/local/bin/browseokay，请先手动确认。"
                       : "A non-symlink file already exists at /usr/local/bin/browseokay.";
      return false;
    }
    std::string existing_target;
    if (ReadSymlinkTargetRaw(kSystemCliPath, &existing_target)) {
      if (existing_target == target_path.value() &&
          access(kSystemCliPath, X_OK) == 0) {
        return true;
      }
      base::FilePath existing_fp(existing_target);
      const base::FilePath resolved_existing =
          existing_fp.IsAbsolute()
              ? existing_fp
              : base::FilePath(kSystemCliDir).Append(existing_fp);
      if (!IsBrowseokayCliTarget(existing_target) &&
          access(resolved_existing.value().c_str(), F_OK) == 0) {
        *error_out = is_zh
                         ? "/usr/local/bin/browseokay 已指向其他程序，未覆盖。"
                         : "/usr/local/bin/browseokay already points to another program.";
        return false;
      }
    }
  }

  struct stat dir_st;
  if (stat(kSystemCliDir, &dir_st) != 0) {
    if (mkdir(kSystemCliDir, 0755) != 0) {
      if (errno == EACCES || errno == EPERM) {
        *permission_denied_out = true;
      } else {
        *error_out = std::string("mkdir /usr/local/bin failed: ") +
                     strerror(errno);
      }
      return false;
    }
  } else if (!S_ISDIR(dir_st.st_mode)) {
    *error_out = "/usr/local/bin exists and is not a directory.";
    return false;
  }

  if (access(kSystemCliDir, W_OK) != 0) {
    if (errno == EACCES || errno == EPERM) {
      *permission_denied_out = true;
    } else {
      *error_out = std::string("access /usr/local/bin failed: ") +
                   strerror(errno);
    }
    return false;
  }

  if (link_exists && unlink(kSystemCliPath) != 0 && errno != ENOENT) {
    if (errno == EACCES || errno == EPERM) {
      *permission_denied_out = true;
    } else {
      *error_out = std::string("unlink failed: ") + strerror(errno);
    }
    return false;
  }

  if (symlink(target_path.value().c_str(), kSystemCliPath) != 0) {
    if (errno == EACCES || errno == EPERM) {
      *permission_denied_out = true;
    } else {
      *error_out = std::string("symlink failed: ") + strerror(errno);
    }
    return false;
  }
  return true;
}

std::string EscapePosixSingleQuotes(std::string_view in) {
  std::string out;
  out.reserve(in.size() + 8);
  for (char c : in) {
    if (c == '\'') {
      out.append("'\\''");
    } else {
      out.push_back(c);
    }
  }
  return out;
}

std::string EscapeAppleScriptLiteral(std::string_view in) {
  std::string out;
  out.reserve(in.size() + 8);
  for (char c : in) {
    if (c == '\\' || c == '"') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  return out;
}

void EnsureBrowseokayCliSymlinksOnBackground(base::FilePath bundle_path) {
  const base::FilePath helper_path = ResolveHelperPathForCliInstall(bundle_path);
  if (helper_path.empty() || !base::PathExists(helper_path)) {
    return;
  }
  std::string err;
  bool permission_denied = false;
  if (!TryCreateSystemSymlinkUnprivileged(helper_path, /*is_zh=*/false, &err,
                                          &permission_denied) &&
      !permission_denied && !err.empty()) {
    VLOG(1) << "browseokay cli: skipped /usr/local/bin symlink: " << err;
  }
}

CliInstallResult InstallCliOnBackground(base::FilePath bundle_path,
                                        bool is_zh) {
  CliInstallResult result;
  result.link_path = kSystemCliPath;

  const base::FilePath helper_path = ResolveHelperPathForCliInstall(bundle_path);
  if (helper_path.empty()) {
    result.error =
        is_zh ? "请先将 Browseokay.app 拖入“应用程序”文件夹后再安装命令行工具。"
              : "Please drag Browseokay.app into the Applications folder "
                "before installing the CLI.";
    return result;
  }
  result.target_path = helper_path.value();
  if (!base::PathExists(helper_path)) {
    result.error = is_zh ? "当前安装包内未找到 browseokay CLI 可执行文件。"
                         : "Could not find the browseokay CLI inside the app bundle.";
    return result;
  }

  std::string err;
  bool permission_denied = false;
  if (TryCreateSystemSymlinkUnprivileged(helper_path, is_zh, &err,
                                         &permission_denied)) {
    result.ok = true;
    return result;
  }
  if (!permission_denied) {
    result.error = std::move(err);
    return result;
  }

  @autoreleasepool {
    const std::string shell_cmd =
        "if [ -e /usr/local/bin/browseokay ] && [ ! -L "
        "/usr/local/bin/browseokay ]; then exit 2; fi; "
        "mkdir -p /usr/local/bin && ln -sfn '" +
        EscapePosixSingleQuotes(helper_path.value()) +
        "' /usr/local/bin/browseokay";
    const std::string prompt =
        is_zh ? "Browseokay 需要管理员权限以在 /usr/local/bin 安装 browseokay "
                "命令行工具。"
              : "Browseokay needs administrator permission to install the "
                "'browseokay' command-line tool in /usr/local/bin.";
    const std::string script =
        "do shell script \"" + EscapeAppleScriptLiteral(shell_cmd) +
        "\" with administrator privileges with prompt \"" +
        EscapeAppleScriptLiteral(prompt) + "\"";

    NSTask* task = [[NSTask alloc] init];
    task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/osascript"];
    task.arguments = @[ @"-e", base::SysUTF8ToNSString(script) ];
    NSPipe* out_pipe = [NSPipe pipe];
    NSPipe* err_pipe = [NSPipe pipe];
    task.standardOutput = out_pipe;
    task.standardError = err_pipe;
    NSError* launch_err = nil;
    if (![task launchAndReturnError:&launch_err]) {
      result.error =
          launch_err ? base::SysNSStringToUTF8(launch_err.localizedDescription)
                     : "Failed to launch osascript.";
      return result;
    }
    [out_pipe.fileHandleForReading readDataToEndOfFile];
    NSData* err_data = [err_pipe.fileHandleForReading readDataToEndOfFile];
    [task waitUntilExit];

    const int status = task.terminationStatus;
    if (status == 0 && access(kSystemCliPath, X_OK) == 0) {
      result.ok = true;
      return result;
    }

    NSString* err_ns =
        [[NSString alloc] initWithData:err_data encoding:NSUTF8StringEncoding];
    std::string err_utf8 = err_ns ? base::SysNSStringToUTF8(err_ns) : "";
    if (err_utf8.find("-128") != std::string::npos ||
        err_utf8.find("User canceled") != std::string::npos) {
      result.canceled = true;
      return result;
    }
    if (status == 2) {
      result.error =
          is_zh ? "已存在非符号链接文件 /usr/local/bin/browseokay，请先手动确认。"
                : "A non-symlink file already exists at /usr/local/bin/browseokay.";
      return result;
    }
    result.error =
        err_utf8.empty()
            ? (is_zh ? "安装失败（权限授权未完成）。"
                     : "Installation failed (authorization did not succeed).")
            : std::string(base::TrimWhitespaceASCII(err_utf8, base::TRIM_ALL));
    return result;
  }
}

void ScheduleRegisterBrowseokayCli() {
  const base::FilePath bundle_path = CurrentOuterBundlePath();
  if (bundle_path.empty()) {
    return;
  }
  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&EnsureBrowseokayCliSymlinksOnBackground, bundle_path));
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

CliInstallStatus GetCliInstallStatus() {
#if !BUILDFLAG(IS_MAC)
  return CliInstallStatus{};
#else
  return InspectCliInstallStatus(CurrentOuterBundlePath());
#endif
}

void InstallCliInPath(base::OnceCallback<void(CliInstallResult)> callback) {
#if !BUILDFLAG(IS_MAC)
  CliInstallResult result;
  result.error = "Unsupported platform";
  std::move(callback).Run(std::move(result));
#else
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const base::FilePath bundle_path = CurrentOuterBundlePath();
  bool is_zh = false;
  if (g_browser_process &&
      g_browser_process->GetApplicationLocale().starts_with("zh")) {
    is_zh = true;
  } else {
    @autoreleasepool {
      NSString* lang = NSLocale.preferredLanguages.firstObject ?: @"en";
      is_zh = [lang hasPrefix:@"zh"];
    }
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&InstallCliOnBackground, bundle_path, is_zh),
      std::move(callback));
#endif
}

}  // namespace browseokay
