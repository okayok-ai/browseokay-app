// Copyright 2026 Okayok AI

#include "chrome/browser/ui/webui/new_tab_page/browseokay_ntp_handler.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/hash/sha1.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/ref_counted_memory.h"
#include "base/no_destructor.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui_data_source.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "base/unguessable_token.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/sync/browseokay_sync_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/customize_chrome/side_panel_controller.h"
#include "chrome/browser/ui/side_panel/side_panel_enums.h"
#include "chrome/browser/ui/views/side_panel/browseokay_ai/browseokay_ai_side_panel_coordinator.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "chrome/grit/new_tab_page_resources.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "ui/base/resource/resource_bundle.h"
#include "url/gurl.h"

namespace {

constexpr char kWallpapersBaseUrl[] =
    "https://api.browseokay.okayok.ai/v1/wallpapers";
constexpr char kNtpCloudBaseUrl[] = "https://api.browseokay.okayok.ai/v1/ntp";
constexpr char kDefaultWallpaperUrl[] =
    "https://models.okayok.ai/wallpapers/v1/full/studio-rays-mint.webp";
constexpr char kDefaultWallpaperLocalUrl[] =
    "chrome://browseokay-asset/default-wallpaper.webp";
constexpr char kBrowseokayAssetOrigin[] = "chrome://browseokay-asset/";
constexpr size_t kMaxWallpaperResponseBytes = 512 * 1024;
constexpr size_t kMaxOnlineWallpaperBytes =
    network::SimpleURLLoader::kMaxBoundedStringDownloadSize;
constexpr size_t kMaxUploadedWallpaperBytes = 12 * 1024 * 1024;
constexpr size_t kMaxUploadedIconBytes = 1 * 1024 * 1024;
constexpr size_t kMaxCachedOnlineWallpapers = 20;
constexpr size_t kMaxCloudResponseBytes = 1024 * 1024;
constexpr size_t kMaxSiteMetaResponseBytes = 64 * 1024;
constexpr base::TimeDelta kCollectionsCacheTtl = base::Minutes(10);

constexpr net::NetworkTrafficAnnotationTag kNtpCloudSyncTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_ntp_cloud_sync", R"(
      semantics {
        sender: "Browseokay New Tab Page"
        description:
          "Synchronizes Browseokay New Tab Page layout and wallpaper preferences "
          "and backup snapshots with the authenticated user's cloud account."
        trigger: "User signs in or modifies New Tab Page settings with sync enabled."
        data: "New Tab Page layout config, site shortcuts JSON, and Bearer token."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Controlled via '与其他设备保持同步' in Browseokay Customize panel."
      })");

constexpr net::NetworkTrafficAnnotationTag kBrowseokayIconProxyTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_icon_proxy", R"(
      semantics {
        sender: "Browseokay New Tab Page"
        description:
          "Fetches vector icon assets from Simple Icons or Lobe Icons CDN "
          "on behalf of same-origin chrome:// WebUI pages."
        trigger: "User views or edits a shortcut using Simple Icons or Lobe Icons."
        data: "Icon slug or filename."
        destination: OTHER
        destination_other: "cdn.simpleicons.org / cdn.jsdelivr.net"
      }
      policy {
        cookies_allowed: NO
        setting: "Icons are only loaded for configured or previewed site shortcuts."
      })");

std::string_view StripQueryAndLeadingSlash(std::string_view path) {
  if (path.starts_with('/')) {
    path.remove_prefix(1);
  }
  const size_t q = path.find('?');
  if (q != std::string_view::npos) {
    path = path.substr(0, q);
  }
  return path;
}

bool IsValidSimpleIconPath(std::string_view rest,
                           std::string* out_slug,
                           std::string* out_hex) {
  if (!rest.ends_with(".svg")) {
    return false;
  }
  rest.remove_suffix(4);
  const size_t slash = rest.find('/');
  if (slash == std::string_view::npos) {
    return false;
  }
  const std::string_view slug = rest.substr(0, slash);
  const std::string_view hex = rest.substr(slash + 1);
  if (slug.empty() || slug.size() > 64 || hex.size() != 6) {
    return false;
  }
  for (char c : slug) {
    if (!base::IsAsciiLower(c) && !base::IsAsciiDigit(c) && c != '_') {
      return false;
    }
  }
  for (char c : hex) {
    if (!base::IsHexDigit(c)) {
      return false;
    }
  }
  *out_slug = std::string(slug);
  *out_hex = std::string(hex);
  return true;
}

bool IsValidLobeIconFilename(std::string_view name) {
  if (name.size() < 5 || name.size() > 80 || !name.ends_with(".svg") ||
      name.find("..") != std::string_view::npos) {
    return false;
  }
  for (char c : name) {
    if (!base::IsAsciiLower(c) && !base::IsAsciiDigit(c) && c != '-' &&
        c != '_' && c != '.') {
      return false;
    }
  }
  return true;
}

void HandleBrowseokayIconRequest(
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    const std::string& raw_path,
    content::WebUIDataSource::GotDataCallback callback) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const std::string clean_path(StripQueryAndLeadingSlash(raw_path));

  static base::NoDestructor<
      std::map<std::string, scoped_refptr<base::RefCountedString>>>
      icon_cache;
  if (auto it = icon_cache->find(clean_path); it != icon_cache->end()) {
    std::move(callback).Run(it->second);
    return;
  }

  std::string upstream_url;
  constexpr std::string_view kSimplePrefix = "bo-icon/simple/";
  constexpr std::string_view kLobePrefix = "bo-icon/lobe/";
  if (std::string_view(clean_path).starts_with(kSimplePrefix)) {
    std::string slug;
    std::string hex;
    if (!IsValidSimpleIconPath(
            std::string_view(clean_path).substr(kSimplePrefix.size()), &slug,
            &hex)) {
      std::move(callback).Run(nullptr);
      return;
    }
    upstream_url = base::StrCat({"https://cdn.simpleicons.org/", slug, "/", hex});
  } else if (std::string_view(clean_path).starts_with(kLobePrefix)) {
    const std::string_view name =
        std::string_view(clean_path).substr(kLobePrefix.size());
    if (!IsValidLobeIconFilename(name)) {
      std::move(callback).Run(nullptr);
      return;
    }
    upstream_url = base::StrCat(
        {"https://cdn.jsdelivr.net/npm/@lobehub/icons-static-svg@1.107.0/icons/",
         name});
  } else {
    std::move(callback).Run(nullptr);
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(upstream_url);
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader = network::SimpleURLLoader::Create(
      std::move(request), kBrowseokayIconProxyTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(8));
  network::SimpleURLLoader* raw_loader = loader.get();
  raw_loader->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(
          [](std::unique_ptr<network::SimpleURLLoader> /*keep_alive*/,
             std::string cache_key,
             content::WebUIDataSource::GotDataCallback cb,
             std::optional<std::string> body) {
            if (!body.has_value() || body->empty()) {
              std::move(cb).Run(nullptr);
              return;
            }
            std::string lower_prefix =
                base::ToLowerASCII(body->substr(0, std::min<size_t>(512, body->size())));
            if (lower_prefix.find("<svg") == std::string::npos) {
              std::move(cb).Run(nullptr);
              return;
            }
            auto data =
                base::MakeRefCounted<base::RefCountedString>(std::move(*body));
            if (icon_cache->size() >= 512) {
              icon_cache->clear();
            }
            icon_cache->insert_or_assign(std::move(cache_key), data);
            std::move(cb).Run(data);
          },
          std::move(loader), clean_path, std::move(callback)),
      256 * 1024);
}

constexpr net::NetworkTrafficAnnotationTag kWallpapersTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_ntp_wallpapers", R"(
      semantics {
        sender: "Browseokay New Tab Page"
        description:
          "Fetches curated wallpaper metadata and optional Pixabay search "
          "results from api.browseokay.okayok.ai for the New Tab Page."
        trigger: "User opens the New Tab Page or Customize side panel."
        data: "Collection/tone/query parameters; no user credentials sent."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Configured via Browseokay Customize Chrome side panel."
      })");

constexpr net::NetworkTrafficAnnotationTag kSiteMetaTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_ntp_site_meta", R"(
      semantics {
        sender: "Browseokay New Tab Page"
        description:
          "Fetches the HTML <title> when adding a custom site shortcut."
        trigger: "User adds or edits a custom site URL in the side panel."
        data: "User-entered website URL; no credentials sent."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting: "User-initiated custom site addition."
      })");

struct CollectionsCache {
  std::optional<base::DictValue> data;
  base::TimeTicks fetched_at;
};

CollectionsCache& GetCollectionsCache() {
  static base::NoDestructor<CollectionsCache> cache;
  return *cache;
}

bool IsValidSourceParam(const std::string& source) {
  return source == "all" || source == "curated" || source == "unsplash" ||
         source == "pixabay" || source == "wallhaven" || source == "nasa" ||
         source == "wikimedia";
}

// Reads a numeric config field that may have been serialized as int or double.
double ReadConfigNumber(const base::DictValue& dict, std::string_view key) {
  if (std::optional<double> d = dict.FindDouble(key)) {
    return *d;
  }
  return 0;
}

// Never let a save with a stale `lastSyncVersion` (e.g. from a side panel that
// loaded state before the NTP finished a cloud push) move the stored sync
// version backwards; that produced false self-conflicts on a single device.
void PreserveMonotonicSyncVersion(PrefService* prefs, base::DictValue& incoming) {
  const std::string& existing_json =
      prefs->GetString(browseokay::kNtpConfigJsonPref);
  if (existing_json.empty()) {
    return;
  }
  std::optional<base::DictValue> existing =
      base::JSONReader::ReadDict(existing_json, base::JSON_PARSE_RFC);
  if (!existing) {
    return;
  }
  const base::DictValue& old_dict = *existing;
  const double old_version = ReadConfigNumber(old_dict, "lastSyncVersion");
  const double new_version = ReadConfigNumber(incoming, "lastSyncVersion");
  if (old_version <= new_version) {
    return;
  }
  incoming.Set("lastSyncVersion", old_version);
  if (const std::string* old_at = old_dict.FindString("lastSyncAt")) {
    incoming.Set("lastSyncAt", *old_at);
  }
}

bool IsValidToneParam(const std::string& tone) {
  return tone == "dark" || tone == "light";
}

void AppendQueryParam(std::string* url,
                      bool* has_query,
                      const std::string& key,
                      const std::string& value,
                      bool escape_value = true) {
  if (value.empty()) {
    return;
  }
  base::StrAppend(url, {*has_query ? "&" : "?", key, "=",
                        escape_value ? base::EscapeQueryParamValue(value,
                                                                   /*use_plus=*/true)
                                     : value});
  *has_query = true;
}

std::string ExtractHtmlTitle(const std::string& html) {
  std::string lower = base::ToLowerASCII(html);
  size_t open_pos = lower.find("<title");
  if (open_pos == std::string::npos) {
    return std::string();
  }
  size_t start = lower.find('>', open_pos);
  if (start == std::string::npos) {
    return std::string();
  }
  start += 1;
  size_t end = lower.find("</title>", start);
  if (end == std::string::npos || end <= start) {
    return std::string();
  }
  std::string raw = html.substr(start, std::min<size_t>(end - start, 256));
  base::ReplaceSubstringsAfterOffset(&raw, 0, "&amp;", "&");
  base::ReplaceSubstringsAfterOffset(&raw, 0, "&lt;", "<");
  base::ReplaceSubstringsAfterOffset(&raw, 0, "&gt;", ">");
  base::ReplaceSubstringsAfterOffset(&raw, 0, "&quot;", "\"");
  base::ReplaceSubstringsAfterOffset(&raw, 0, "&#39;", "'");
  base::ReplaceSubstringsAfterOffset(&raw, 0, "&nbsp;", " ");
  base::TrimWhitespaceASCII(raw, base::TRIM_ALL, &raw);
  return raw;
}

Profile* GetProfileSafely(content::WebUI* web_ui) {
  if (!web_ui || !web_ui->GetWebContents()) {
    return nullptr;
  }
  return Profile::FromWebUI(web_ui);
}

base::FilePath GetBrowseokayAssetsDir(const base::FilePath& profile_path,
                                      std::string_view subdir) {
  return profile_path.Append(FILE_PATH_LITERAL("Browseokay"))
      .AppendASCII(subdir);
}

bool IsValidAssetFilename(std::string_view name) {
  if (name.size() < 8 || name.size() > 80 ||
      name.find("..") != std::string_view::npos ||
      name.find('/') != std::string_view::npos ||
      name.find('\\') != std::string_view::npos) {
    return false;
  }
  for (char c : name) {
    if (!base::IsAsciiLower(c) && !base::IsAsciiDigit(c) && c != '_' &&
        c != '-' && c != '.') {
      return false;
    }
  }
  return name.ends_with(".webp") || name.ends_with(".jpg") ||
         name.ends_with(".jpeg") || name.ends_with(".png");
}

std::string_view DetectImageExtension(std::string_view bytes) {
  if (bytes.size() >= 12 && bytes.substr(0, 4) == "RIFF" &&
      bytes.substr(8, 4) == "WEBP") {
    return ".webp";
  }
  if (bytes.size() >= 3 && static_cast<uint8_t>(bytes[0]) == 0xFF &&
      static_cast<uint8_t>(bytes[1]) == 0xD8 &&
      static_cast<uint8_t>(bytes[2]) == 0xFF) {
    return ".jpg";
  }
  if (bytes.size() >= 8 &&
      bytes.substr(0, 8) == "\x89PNG\r\n\x1a\n") {
    return ".png";
  }
  return "";
}

std::string ShortSha1Hex(std::string_view input) {
  return base::HexEncodeLower(base::SHA1Hash(base::as_byte_span(input)))
      .substr(0, 24);
}

std::string FindExistingCachedWallpaper(const base::FilePath& dir,
                                        const std::string& prefix) {
  for (std::string_view ext : {".webp", ".jpg", ".png"}) {
    std::string filename = base::StrCat({prefix, ext});
    if (base::PathExists(dir.AppendASCII(filename))) {
      return filename;
    }
  }
  return "";
}

bool WriteAssetFileOnBackground(const base::FilePath& dir,
                                const std::string& filename,
                                std::string bytes,
                                bool prune_cached_wallpapers) {
  if (!base::CreateDirectory(dir)) {
    return false;
  }
  const base::FilePath target = dir.AppendASCII(filename);
  const base::FilePath tmp = dir.AppendASCII(base::StrCat(
      {filename, ".", base::UnguessableToken::Create().ToString(), ".tmp"}));
  if (!base::WriteFile(tmp, bytes)) {
    base::DeleteFile(tmp);
    return false;
  }
  if (!base::ReplaceFile(tmp, target, nullptr)) {
    base::DeleteFile(tmp);
    return false;
  }
  if (prune_cached_wallpapers) {
    std::vector<std::pair<base::Time, base::FilePath>> cached;
    base::FileEnumerator it(dir, /*recursive=*/false,
                            base::FileEnumerator::FILES,
                            FILE_PATH_LITERAL("wp_*"));
    for (base::FilePath p = it.Next(); !p.empty(); p = it.Next()) {
      if (p == target || p.Extension() == FILE_PATH_LITERAL(".tmp")) {
        continue;
      }
      cached.emplace_back(it.GetInfo().GetLastModifiedTime(), std::move(p));
    }
    if (cached.size() >= kMaxCachedOnlineWallpapers) {
      std::sort(cached.begin(), cached.end(),
                [](const auto& a, const auto& b) {
                  return a.first > b.first;
                });
      for (size_t i = kMaxCachedOnlineWallpapers - 1; i < cached.size(); ++i) {
        base::DeleteFile(cached[i].second);
      }
    }
  }
  return true;
}

scoped_refptr<base::RefCountedMemory> ReadAssetFileOnBackground(
    const base::FilePath& path) {
  std::string data;
  if (!base::ReadFileToStringWithMaxSize(
          path, &data, kMaxUploadedWallpaperBytes + 1024 * 1024)) {
    return nullptr;
  }
  return base::MakeRefCounted<base::RefCountedString>(std::move(data));
}

std::set<std::string>& GetInFlightWallpaperUrls() {
  static base::NoDestructor<std::set<std::string>> urls;
  return *urls;
}

std::set<BrowseokayNtpHandler*>& GetLiveHandlers() {
  static base::NoDestructor<std::set<BrowseokayNtpHandler*>> handlers;
  return *handlers;
}

class BrowseokayAssetSource : public content::URLDataSource {
 public:
  explicit BrowseokayAssetSource(base::FilePath profile_path)
      : profile_path_(std::move(profile_path)) {}

  ~BrowseokayAssetSource() override = default;

  std::string GetSource() override { return "browseokay-asset"; }

  void StartDataRequest(const GURL& url,
                        const content::WebContents::Getter& wc_getter,
                        GotDataCallback callback) override {
    const std::string req_path = content::URLDataSource::URLToRequestPath(url);
    const std::string_view clean = StripQueryAndLeadingSlash(req_path);
    if (clean == "default-wallpaper.webp") {
      std::move(callback).Run(
          ui::ResourceBundle::GetSharedInstance().LoadDataResourceBytes(
              IDR_NEW_TAB_PAGE_STUDIO_RAYS_MINT_WEBP));
      return;
    }

    constexpr std::string_view kWallpapersPrefix = "wallpapers/";
    constexpr std::string_view kIconsPrefix = "icons/";
    std::string_view subdir;
    std::string_view filename;
    if (clean.starts_with(kWallpapersPrefix)) {
      subdir = "Wallpapers";
      filename = clean.substr(kWallpapersPrefix.size());
    } else if (clean.starts_with(kIconsPrefix)) {
      subdir = "Icons";
      filename = clean.substr(kIconsPrefix.size());
    } else {
      std::move(callback).Run(nullptr);
      return;
    }

    if (!IsValidAssetFilename(filename)) {
      std::move(callback).Run(nullptr);
      return;
    }

    base::FilePath file_path =
        GetBrowseokayAssetsDir(profile_path_, subdir).AppendASCII(filename);
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&ReadAssetFileOnBackground, std::move(file_path)),
        std::move(callback));
  }

  std::string GetMimeType(const GURL& url) override {
    const std::string_view path = StripQueryAndLeadingSlash(url.path());
    if (base::EndsWith(path, ".webp", base::CompareCase::INSENSITIVE_ASCII)) {
      return "image/webp";
    }
    if (base::EndsWith(path, ".jpg", base::CompareCase::INSENSITIVE_ASCII) ||
        base::EndsWith(path, ".jpeg", base::CompareCase::INSENSITIVE_ASCII)) {
      return "image/jpeg";
    }
    if (base::EndsWith(path, ".png", base::CompareCase::INSENSITIVE_ASCII)) {
      return "image/png";
    }
    return "application/octet-stream";
  }

  bool ShouldReplaceExistingSource() override { return false; }

  bool AllowCaching() override { return true; }

  bool ShouldServeMimeTypeAsContentTypeHeader() override { return true; }

  std::string GetAccessControlAllowOriginForOrigin(
      const std::string& origin) override {
    if (origin == "chrome://new-tab-page" ||
        origin == "chrome://customize-chrome-side-panel.top-chrome") {
      return origin;
    }
    return std::string();
  }

 private:
  base::FilePath profile_path_;
};

}  // namespace

BrowseokayNtpHandler::BrowseokayNtpHandler() = default;

BrowseokayNtpHandler::~BrowseokayNtpHandler() {
  ClearPublishedSitePreview();
  GetLiveHandlers().erase(this);
  ReleaseOwnedWallpaperCacheUrls();
}

void BrowseokayNtpHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "browseokayNtpGetState",
      base::BindRepeating(&BrowseokayNtpHandler::HandleGetState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpSaveState",
      base::BindRepeating(&BrowseokayNtpHandler::HandleSaveState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpResetAll",
      base::BindRepeating(&BrowseokayNtpHandler::HandleResetAll,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpFetchCollections",
      base::BindRepeating(&BrowseokayNtpHandler::HandleFetchCollections,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpFetchDaily",
      base::BindRepeating(&BrowseokayNtpHandler::HandleFetchDaily,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpFetchRandom",
      base::BindRepeating(&BrowseokayNtpHandler::HandleFetchRandom,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpSearchWallpapers",
      base::BindRepeating(&BrowseokayNtpHandler::HandleSearchWallpapers,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpOpenAiSidePanel",
      base::BindRepeating(&BrowseokayNtpHandler::HandleOpenAiSidePanel,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpOpenCustomize",
      base::BindRepeating(&BrowseokayNtpHandler::HandleOpenCustomize,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpClearPendingAction",
      base::BindRepeating(&BrowseokayNtpHandler::HandleClearPendingAction,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpFetchSiteTitle",
      base::BindRepeating(&BrowseokayNtpHandler::HandleFetchSiteTitle,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpProbeSiteFavicon",
      base::BindRepeating(&BrowseokayNtpHandler::HandleProbeSiteFavicon,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpGetAccountStatus",
      base::BindRepeating(&BrowseokayNtpHandler::HandleGetAccountStatus,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpStartSignIn",
      base::BindRepeating(&BrowseokayNtpHandler::HandleStartSignIn,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpCloudFetch",
      base::BindRepeating(&BrowseokayNtpHandler::HandleCloudFetch,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpCloudPush",
      base::BindRepeating(&BrowseokayNtpHandler::HandleCloudPush,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpListSnapshots",
      base::BindRepeating(&BrowseokayNtpHandler::HandleListSnapshots,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpCreateSnapshot",
      base::BindRepeating(&BrowseokayNtpHandler::HandleCreateSnapshot,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpRestoreSnapshot",
      base::BindRepeating(&BrowseokayNtpHandler::HandleRestoreSnapshot,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpTrackWallpaper",
      base::BindRepeating(&BrowseokayNtpHandler::HandleTrackWallpaper,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpSaveLocalAsset",
      base::BindRepeating(&BrowseokayNtpHandler::HandleSaveLocalAsset,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "browseokayNtpPreviewSite",
      base::BindRepeating(&BrowseokayNtpHandler::HandlePreviewSite,
                          base::Unretained(this)));
}

void BrowseokayNtpHandler::OnJavascriptAllowed() {
  GetLiveHandlers().insert(this);
  account_observation_.Reset();
  account_observation_.Observe(browseokay::BrowseokayAccountService::GetInstance());
  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (!prefs) {
    return;
  }
  pref_registrar_.Reset();
  pref_registrar_.Init(prefs);
  auto callback = base::BindRepeating(&BrowseokayNtpHandler::OnNtpPrefChanged,
                                      base::Unretained(this));
  pref_registrar_.Add(browseokay::kNtpWallpaperJsonPref, callback);
  pref_registrar_.Add(browseokay::kNtpDimPref, callback);
  pref_registrar_.Add(browseokay::kNtpBlurPref, callback);
  pref_registrar_.Add(browseokay::kNtpMinimalModePref, callback);
  pref_registrar_.Add(browseokay::kNtpShowClockPref, callback);
  pref_registrar_.Add(browseokay::kNtpDailyWallpaperPref, callback);
  pref_registrar_.Add(browseokay::kNtpDailyLastDatePref, callback);
  pref_registrar_.Add(browseokay::kNtpConfigJsonPref, callback);
  pref_registrar_.Add(browseokay::kNtpSitesJsonPref, callback);
  pref_registrar_.Add(browseokay::kNtpPendingActionJsonPref, callback);
}

void BrowseokayNtpHandler::OnJavascriptDisallowed() {
  ClearPublishedSitePreview();
  GetLiveHandlers().erase(this);
  account_observation_.Reset();
  pref_registrar_.RemoveAll();
  active_loaders_.clear();
  ReleaseOwnedWallpaperCacheUrls();
  weak_factory_.InvalidateWeakPtrs();
}

void BrowseokayNtpHandler::OnAccountChanged(
    const browseokay::AccountState& /*state*/) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  Profile* profile = GetProfileSafely(web_ui());
  if (!profile) {
    return;
  }
  base::DictValue acct =
      browseokay::BrowseokayAccountService::GetInstance()
          ->GetState(profile)
          .ToDict();
  acct.Set("ok", true);
  FireWebUIListener("browseokay-account-changed", acct);
}

void BrowseokayNtpHandler::HandlePreviewSite(const base::ListValue& args) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  if (args.size() >= 3 && args[0].is_int() && args[1].is_int() &&
      args[2].is_dict()) {
    Profile* profile = GetProfileSafely(web_ui());
    if (!profile) {
      return;
    }
    base::DictValue msg;
    msg.Set("index", args[0].GetInt());
    msg.Set("childIndex", args[1].GetInt());
    msg.Set("site", args[2].GetDict().Clone());
    has_published_site_preview_ = true;
    const std::vector<BrowseokayNtpHandler*> handlers(GetLiveHandlers().begin(),
                                                      GetLiveHandlers().end());
    for (BrowseokayNtpHandler* h : handlers) {
      if (h != this && h->IsJavascriptAllowed() &&
          GetProfileSafely(h->web_ui()) == profile) {
        h->FireWebUIListener("browseokay-ntp-site-preview", msg);
      }
    }
    return;
  }
  ClearPublishedSitePreview();
}

void BrowseokayNtpHandler::ClearPublishedSitePreview() {
  if (!has_published_site_preview_) {
    return;
  }
  has_published_site_preview_ = false;
  Profile* profile = GetProfileSafely(web_ui());
  const std::vector<BrowseokayNtpHandler*> handlers(GetLiveHandlers().begin(),
                                                    GetLiveHandlers().end());
  for (BrowseokayNtpHandler* h : handlers) {
    if (h != this && h->IsJavascriptAllowed()) {
      Profile* other_profile = GetProfileSafely(h->web_ui());
      if (!profile ? (other_profile != nullptr) : (other_profile == profile)) {
        h->FireWebUIListener("browseokay-ntp-site-preview", base::Value());
      }
    }
  }
}

base::DictValue BrowseokayNtpHandler::BuildStateDict() {
  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;

  base::DictValue state;
  base::Value wallpaper_val;
  base::Value config_val;
  base::Value sites_val;
  base::Value pending_action_val;
  int dim = 18;
  int blur = 0;
  bool minimal_mode = false;
  bool show_clock = true;
  bool daily_wallpaper = false;
  std::string daily_last_date;

  if (prefs) {
    if (prefs->HasPrefPath(browseokay::kNtpWallpaperJsonPref)) {
      const std::string& wallpaper_json =
          prefs->GetString(browseokay::kNtpWallpaperJsonPref);
      if (!wallpaper_json.empty()) {
        if (auto parsed = base::JSONReader::ReadDict(wallpaper_json,
                                                     base::JSON_PARSE_RFC)) {
          wallpaper_val = base::Value(std::move(*parsed));
        }
      }
    } else {
      // Default wallpaper for new users and after Reset All: 光束 · 薄荷.
      base::DictValue default_wp;
      default_wp.Set("id", "studio-rays-mint");
      default_wp.Set("collection", "studio-rays");
      default_wp.Set("type", "image");
      default_wp.Set("title", "光束 · 薄荷");
      default_wp.Set("credit", "Okayok Studio");
      default_wp.Set("tone", "light");
      default_wp.Set("dominant_color", "#bce1dc");
      default_wp.Set("width", 3456);
      default_wp.Set("height", 2304);
      default_wp.Set("url", kDefaultWallpaperUrl);
      default_wp.Set("thumb_url", kDefaultWallpaperLocalUrl);
      default_wp.Set("local_url", kDefaultWallpaperLocalUrl);
      wallpaper_val = base::Value(std::move(default_wp));
    }
    const std::string& config_json =
        prefs->GetString(browseokay::kNtpConfigJsonPref);
    if (!config_json.empty()) {
      if (auto parsed =
              base::JSONReader::ReadDict(config_json, base::JSON_PARSE_RFC)) {
        config_val = base::Value(std::move(*parsed));
      }
    }
    const std::string& sites_json =
        prefs->GetString(browseokay::kNtpSitesJsonPref);
    if (!sites_json.empty()) {
      if (auto parsed =
              base::JSONReader::ReadList(sites_json, base::JSON_PARSE_RFC)) {
        sites_val = base::Value(std::move(*parsed));
      }
    }
    const std::string& pending_json =
        prefs->GetString(browseokay::kNtpPendingActionJsonPref);
    if (!pending_json.empty()) {
      if (auto parsed =
              base::JSONReader::ReadDict(pending_json, base::JSON_PARSE_RFC)) {
        pending_action_val = base::Value(std::move(*parsed));
      }
    }

    dim = prefs->HasPrefPath(browseokay::kNtpDimPref)
              ? std::clamp(prefs->GetInteger(browseokay::kNtpDimPref), 0, 70)
              : (prefs->HasPrefPath(browseokay::kNtpWallpaperJsonPref) ? 18
                                                                      : 0);
    blur = std::clamp(prefs->GetInteger(browseokay::kNtpBlurPref), 0, 20);
    minimal_mode = prefs->GetBoolean(browseokay::kNtpMinimalModePref);
    show_clock = prefs->GetBoolean(browseokay::kNtpShowClockPref);
    daily_wallpaper = prefs->GetBoolean(browseokay::kNtpDailyWallpaperPref);
    daily_last_date = prefs->GetString(browseokay::kNtpDailyLastDatePref);
  }

  state.Set("wallpaper", std::move(wallpaper_val));
  state.Set("config", std::move(config_val));
  state.Set("sites", std::move(sites_val));
  state.Set("pendingAction", std::move(pending_action_val));
  state.Set("dim", dim);
  state.Set("blur", blur);
  state.Set("minimalMode", minimal_mode);
  state.Set("showClock", show_clock);
  state.Set("dailyWallpaper", daily_wallpaper);
  state.Set("dailyLastDate", daily_last_date);
  return state;
}

void BrowseokayNtpHandler::OnNtpPrefChanged() {
  if (is_saving_ || !IsJavascriptAllowed()) {
    return;
  }
  NotifyStateChanged();
}

void BrowseokayNtpHandler::NotifyStateChanged() {
  if (!IsJavascriptAllowed()) {
    return;
  }
  FireWebUIListener("browseokay-ntp-state-changed", BuildStateDict());
}

void BrowseokayNtpHandler::HandleGetState(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  base::DictValue state = BuildStateDict();
  if (const base::DictValue* wp = state.FindDict("wallpaper")) {
    MaybeCacheActiveWallpaper(*wp);
  }
  ResolveJavascriptCallback(base::Value(callback_id), std::move(state));
}

void BrowseokayNtpHandler::HandleSaveState(const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_dict()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  const base::DictValue& payload = args[1].GetDict();

  std::optional<base::DictValue> wp_to_cache;
  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (prefs) {
    is_saving_ = true;
    const bool has_config_patch = payload.Find("config") != nullptr;
    bool synced_data_mutated = false;
    if (const base::Value* wallpaper = payload.Find("wallpaper")) {
      synced_data_mutated = true;
      if (wallpaper->is_dict()) {
        base::DictValue next_wp = wallpaper->GetDict().Clone();
        const std::string* wp_url = next_wp.FindString("url");
        if (wp_url && *wp_url == kDefaultWallpaperUrl) {
          next_wp.Set("local_url", kDefaultWallpaperLocalUrl);
        } else {
          wp_to_cache = next_wp.Clone();
        }
        std::string serialized;
        if (base::JSONWriter::Write(next_wp, &serialized)) {
          prefs->SetString(browseokay::kNtpWallpaperJsonPref, serialized);
        }
      } else if (wallpaper->is_none()) {
        // Store empty string explicitly so HasPrefPath() stays true and the
        // cleared state is preserved instead of reverting to the default image.
        prefs->SetString(browseokay::kNtpWallpaperJsonPref, "");
      }
    }
    if (const base::Value* config = payload.Find("config")) {
      if (config->is_dict()) {
        base::DictValue next_config = config->GetDict().Clone();
        PreserveMonotonicSyncVersion(prefs, next_config);
        std::string serialized;
        if (base::JSONWriter::Write(next_config, &serialized)) {
          prefs->SetString(browseokay::kNtpConfigJsonPref, serialized);
        }
      } else if (config->is_none()) {
        prefs->ClearPref(browseokay::kNtpConfigJsonPref);
      }
    }
    if (const base::Value* sites = payload.Find("sites")) {
      synced_data_mutated = true;
      if (sites->is_list()) {
        std::string serialized;
        if (base::JSONWriter::Write(*sites, &serialized)) {
          prefs->SetString(browseokay::kNtpSitesJsonPref, serialized);
        }
      } else if (sites->is_none()) {
        prefs->ClearPref(browseokay::kNtpSitesJsonPref);
      }
    }
    if (const base::Value* pending = payload.Find("pendingAction")) {
      if (pending->is_dict()) {
        std::string serialized;
        if (base::JSONWriter::Write(*pending, &serialized)) {
          prefs->SetString(browseokay::kNtpPendingActionJsonPref, serialized);
        }
      } else if (pending->is_none()) {
        prefs->ClearPref(browseokay::kNtpPendingActionJsonPref);
      }
    }
    if (std::optional<int> dim = payload.FindInt("dim")) {
      synced_data_mutated = true;
      prefs->SetInteger(browseokay::kNtpDimPref, std::clamp(*dim, 0, 70));
    }
    if (std::optional<int> blur = payload.FindInt("blur")) {
      synced_data_mutated = true;
      prefs->SetInteger(browseokay::kNtpBlurPref, std::clamp(*blur, 0, 20));
    }
    if (std::optional<bool> minimal = payload.FindBool("minimalMode")) {
      synced_data_mutated = true;
      prefs->SetBoolean(browseokay::kNtpMinimalModePref, *minimal);
    }
    if (std::optional<bool> show_clock = payload.FindBool("showClock")) {
      synced_data_mutated = true;
      prefs->SetBoolean(browseokay::kNtpShowClockPref, *show_clock);
    }
    if (std::optional<bool> daily = payload.FindBool("dailyWallpaper")) {
      synced_data_mutated = true;
      prefs->SetBoolean(browseokay::kNtpDailyWallpaperPref, *daily);
    }
    if (const std::string* date = payload.FindString("dailyLastDate")) {
      prefs->SetString(browseokay::kNtpDailyLastDatePref, *date);
    }
    if (synced_data_mutated && !has_config_patch) {
      base::DictValue next_config;
      const std::string& cfg_json =
          prefs->GetString(browseokay::kNtpConfigJsonPref);
      if (!cfg_json.empty()) {
        if (auto parsed =
                base::JSONReader::ReadDict(cfg_json, base::JSON_PARSE_RFC)) {
          next_config = std::move(*parsed);
        }
      }
      const double last_synced =
          next_config.FindDouble("lastSyncedLocalModifiedAt").value_or(0.0);
      const double now_ms = std::max(
          static_cast<double>(base::Time::Now().InMillisecondsSinceUnixEpoch()),
          last_synced + 1.0);
      next_config.Set("localModifiedAt", now_ms);
      std::string serialized;
      if (base::JSONWriter::Write(next_config, &serialized)) {
        prefs->SetString(browseokay::kNtpConfigJsonPref, serialized);
      }
    }
    is_saving_ = false;
    NotifyStateChanged();
  }

  if (wp_to_cache.has_value()) {
    MaybeCacheActiveWallpaper(*wp_to_cache);
  }
  if (profile) {
    browseokay::BrowseokaySyncService::GetInstance()->ScheduleNtpPush(profile);
  }

  base::DictValue res;
  res.Set("ok", prefs != nullptr);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleResetAll(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();

  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (prefs) {
    is_saving_ = true;
    prefs->ClearPref(browseokay::kNtpWallpaperJsonPref);
    prefs->ClearPref(browseokay::kNtpDimPref);
    prefs->ClearPref(browseokay::kNtpBlurPref);
    prefs->ClearPref(browseokay::kNtpMinimalModePref);
    prefs->ClearPref(browseokay::kNtpShowClockPref);
    prefs->ClearPref(browseokay::kNtpDailyWallpaperPref);
    prefs->ClearPref(browseokay::kNtpDailyLastDatePref);
    prefs->ClearPref(browseokay::kNtpConfigJsonPref);
    prefs->ClearPref(browseokay::kNtpSitesJsonPref);
    prefs->ClearPref(browseokay::kNtpPendingActionJsonPref);
    is_saving_ = false;
    NotifyStateChanged();
  }

  base::DictValue res;
  res.Set("ok", prefs != nullptr);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleFetchCollections(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();

  CollectionsCache& cache = GetCollectionsCache();
  if (cache.data.has_value() &&
      (base::TimeTicks::Now() - cache.fetched_at) < kCollectionsCacheTtl) {
    base::DictValue res;
    res.Set("ok", true);
    res.Set("data", cache.data->Clone());
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  FetchWallpaperJson(callback_id,
                     base::StrCat({kWallpapersBaseUrl, "/collections"}),
                     /*cache_as_collections=*/true);
}

void BrowseokayNtpHandler::HandleFetchDaily(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  std::string url = base::StrCat({kWallpapersBaseUrl, "/daily"});
  bool has_query = false;
  if (args.size() >= 2) {
    if (args[1].is_string()) {
      const std::string& source = args[1].GetString();
      if (IsValidSourceParam(source)) {
        AppendQueryParam(&url, &has_query, "source", source, false);
      }
    } else if (args[1].is_dict()) {
      const base::DictValue& opts = args[1].GetDict();
      if (const std::string* source = opts.FindString("source");
          source && IsValidSourceParam(*source)) {
        AppendQueryParam(&url, &has_query, "source", *source, false);
      }
      if (const std::string* tone = opts.FindString("tone");
          tone && IsValidToneParam(*tone)) {
        AppendQueryParam(&url, &has_query, "tone", *tone, false);
      }
    }
  }
  FetchWallpaperJson(callback_id, url, /*cache_as_collections=*/false);
}

void BrowseokayNtpHandler::HandleFetchRandom(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  std::string url = base::StrCat({kWallpapersBaseUrl, "/random"});
  bool has_query = false;
  if (args.size() >= 2) {
    if (args[1].is_string()) {
      const std::string& tone = args[1].GetString();
      if (IsValidToneParam(tone)) {
        AppendQueryParam(&url, &has_query, "tone", tone, false);
      }
    } else if (args[1].is_dict()) {
      const base::DictValue& opts = args[1].GetDict();
      if (const std::string* tone = opts.FindString("tone");
          tone && IsValidToneParam(*tone)) {
        AppendQueryParam(&url, &has_query, "tone", *tone, false);
      }
      if (const std::string* source = opts.FindString("source");
          source && IsValidSourceParam(*source)) {
        AppendQueryParam(&url, &has_query, "source", *source, false);
      }
      if (const std::string* exclude = opts.FindString("exclude");
          exclude && !exclude->empty()) {
        AppendQueryParam(&url, &has_query, "exclude", *exclude);
      }
    }
  }
  FetchWallpaperJson(callback_id, url, /*cache_as_collections=*/false);
}

void BrowseokayNtpHandler::HandleSearchWallpapers(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();

  std::string query;
  std::string source;
  std::string color;
  std::string category;
  int page = 1;
  int per_page = 24;

  if (args[1].is_string()) {
    query = args[1].GetString();
  } else if (args[1].is_dict()) {
    const base::DictValue& params = args[1].GetDict();
    if (const std::string* q = params.FindString("q")) {
      query = *q;
    }
    if (const std::string* s = params.FindString("source");
        s && IsValidSourceParam(*s)) {
      source = *s;
    }
    if (const std::string* c = params.FindString("color")) {
      color = *c;
    }
    if (const std::string* cat = params.FindString("category")) {
      category = *cat;
    }
    if (std::optional<int> p = params.FindInt("page")) {
      page = std::clamp(*p, 1, 20);
    }
    if (std::optional<int> pp = params.FindInt("perPage")) {
      per_page = std::clamp(*pp, 1, 50);
    }
  } else {
    return;
  }

  base::TrimWhitespaceASCII(query, base::TRIM_ALL, &query);
  base::TrimWhitespaceASCII(color, base::TRIM_ALL, &color);
  base::TrimWhitespaceASCII(category, base::TRIM_ALL, &category);

  if (query.empty() && color.empty() && category.empty() && source.empty()) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", "请输入搜索关键词或选择筛选条件");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  std::string url = base::StrCat({kWallpapersBaseUrl, "/search"});
  bool has_query = false;
  AppendQueryParam(&url, &has_query, "q", query);
  AppendQueryParam(&url, &has_query, "source", source, false);
  AppendQueryParam(&url, &has_query, "color", color);
  AppendQueryParam(&url, &has_query, "category", category);
  AppendQueryParam(&url, &has_query, "page", base::NumberToString(page), false);
  AppendQueryParam(&url, &has_query, "per_page", base::NumberToString(per_page),
                   false);
  FetchWallpaperJson(callback_id, url, /*cache_as_collections=*/false);
}

void BrowseokayNtpHandler::HandleTrackWallpaper(const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  const std::string& id = args[1].GetString();
  if (!base::StartsWith(id, "unsplash-") || id.size() > 64) {
    base::DictValue res;
    res.Set("ok", false);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }
  std::string url = base::StrCat({kWallpapersBaseUrl, "/track"});
  bool has_query = false;
  AppendQueryParam(&url, &has_query, "id", id);
  FetchWallpaperJson(callback_id, url, /*cache_as_collections=*/false);
}

void BrowseokayNtpHandler::HandleOpenAiSidePanel(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();

  bool opened = false;
  if (content::WebContents* contents = web_ui()->GetWebContents()) {
    if (auto* browser = webui::GetBrowserWindowInterface(contents)) {
      if (auto* coord = BrowseokayAiSidePanelCoordinator::From(browser)) {
        coord->Show(SidePanelOpenTrigger::kNewTabPage);
        opened = true;
      }
    }
  }

  base::DictValue res;
  res.Set("ok", opened);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleOpenCustomize(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();

  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (prefs) {
    if (args.size() >= 2 && args[1].is_dict()) {
      base::DictValue action = args[1].GetDict().Clone();
      action.Set(
          "nonce",
          static_cast<double>(
              base::Time::Now().InMillisecondsSinceUnixEpoch()));
      std::string serialized;
      if (base::JSONWriter::Write(action, &serialized)) {
        prefs->SetString(browseokay::kNtpPendingActionJsonPref, serialized);
      }
    } else {
      prefs->ClearPref(browseokay::kNtpPendingActionJsonPref);
    }
  }

  bool opened = false;
  if (content::WebContents* contents = web_ui()->GetWebContents()) {
    tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(contents);
    if (!tab) {
      if (auto* browser = webui::GetBrowserWindowInterface(contents)) {
        if (auto* tab_list = TabListInterface::From(browser)) {
          tab = tab_list->GetActiveTab();
        }
      }
    }
    if (tab) {
      if (auto* controller = customize_chrome::SidePanelController::Get(
              tab->GetUnownedUserDataHost())) {
        controller->OpenSidePanel(SidePanelOpenTrigger::kNewTabPage,
                                  std::nullopt);
        opened = true;
      }
    }
  }

  base::DictValue res;
  res.Set("ok", opened);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleClearPendingAction(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();

  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (prefs) {
    is_saving_ = true;
    prefs->ClearPref(browseokay::kNtpPendingActionJsonPref);
    is_saving_ = false;
  }

  base::DictValue res;
  res.Set("ok", prefs != nullptr);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleFetchSiteTitle(const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  const GURL target_url(args[1].GetString());
  if (!target_url.is_valid() || !target_url.SchemeIsHTTPOrHTTPS()) {
    base::DictValue res;
    res.Set("ok", false);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  Profile* profile = GetProfileSafely(web_ui());
  content::StoragePartition* partition =
      profile ? profile->GetDefaultStoragePartition() : nullptr;
  auto factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  if (!factory) {
    base::DictValue res;
    res.Set("ok", false);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = target_url;
  req->method = "GET";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader = network::SimpleURLLoader::Create(std::move(req),
                                                 kSiteMetaTrafficAnnotation);
  loader->SetAllowHttpErrorResults(false);
  loader->SetTimeoutDuration(base::Seconds(4));

  network::SimpleURLLoader* raw_loader = loader.get();
  active_loaders_[callback_id] = std::move(loader);
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayNtpHandler::OnSiteHtmlFetched,
                     weak_factory_.GetWeakPtr(), callback_id),
      kMaxSiteMetaResponseBytes);
}

void BrowseokayNtpHandler::OnSiteHtmlFetched(
    std::string callback_id,
    std::optional<std::string> response_body) {
  active_loaders_.erase(callback_id);
  if (!IsJavascriptAllowed()) {
    return;
  }

  base::DictValue res;
  if (!response_body.has_value()) {
    res.Set("ok", false);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  std::string title = ExtractHtmlTitle(*response_body);
  res.Set("ok", !title.empty());
  if (!title.empty()) {
    res.Set("title", title);
  }
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleProbeSiteFavicon(const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  const GURL target_url(args[1].GetString());
  if (!target_url.is_valid() || !target_url.SchemeIsHTTPOrHTTPS()) {
    base::DictValue res;
    res.Set("ok", false);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  const std::string host = base::ToLowerASCII(target_url.host());
  if (host == "localhost" || host == "127.0.0.1" || host.ends_with(".local") ||
      target_url.HostIsIPAddress()) {
    base::DictValue res;
    res.Set("ok", true);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  Profile* profile = GetProfileSafely(web_ui());
  content::StoragePartition* partition =
      profile ? profile->GetDefaultStoragePartition() : nullptr;
  auto factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  if (!factory) {
    base::DictValue res;
    res.Set("ok", false);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  std::string origin = target_url.DeprecatedGetOriginAsURL().spec();
  if (!origin.empty() && origin.back() == '/') {
    origin.pop_back();
  }
  const std::string probe_url = base::StrCat({
      "https://t0.gstatic.com/faviconV2?client=SOCIAL&type=FAVICON&fallback_opts=TYPE,SIZE,URL&url=",
      base::EscapeQueryParamValue(origin, /*use_plus=*/false),
      "&size=128",
  });

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(probe_url);
  req->method = "HEAD";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader = network::SimpleURLLoader::Create(std::move(req),
                                                 kSiteMetaTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->SetTimeoutDuration(base::Seconds(3));

  network::SimpleURLLoader* raw_loader = loader.get();
  active_loaders_[callback_id] = std::move(loader);
  raw_loader->DownloadHeadersOnly(
      factory.get(),
      base::BindOnce(&BrowseokayNtpHandler::OnSiteFaviconProbed,
                     weak_factory_.GetWeakPtr(), callback_id));
}

void BrowseokayNtpHandler::OnSiteFaviconProbed(
    std::string callback_id,
    scoped_refptr<net::HttpResponseHeaders> headers) {
  active_loaders_.erase(callback_id);
  if (!IsJavascriptAllowed()) {
    return;
  }
  const bool ok =
      headers && headers->response_code() >= 200 && headers->response_code() < 300;
  base::DictValue res;
  res.Set("ok", ok);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::FetchWallpaperJson(const std::string& callback_id,
                                                const std::string& url,
                                                bool cache_as_collections) {
  Profile* profile = GetProfileSafely(web_ui());
  content::StoragePartition* partition =
      profile ? profile->GetDefaultStoragePartition() : nullptr;
  auto factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  if (!factory) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", "网络服务不可用");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(url);
  req->method = "GET";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto loader = network::SimpleURLLoader::Create(std::move(req),
                                                 kWallpapersTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->SetTimeoutDuration(base::Seconds(10));

  network::SimpleURLLoader* raw_loader = loader.get();
  active_loaders_[callback_id] = std::move(loader);
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayNtpHandler::OnWallpaperJsonFetched,
                     weak_factory_.GetWeakPtr(), callback_id,
                     cache_as_collections),
      kMaxWallpaperResponseBytes);
}

void BrowseokayNtpHandler::OnWallpaperJsonFetched(
    std::string callback_id,
    bool cache_as_collections,
    std::optional<std::string> response_body) {
  auto it = active_loaders_.find(callback_id);
  std::unique_ptr<network::SimpleURLLoader> loader;
  if (it != active_loaders_.end()) {
    loader = std::move(it->second);
    active_loaders_.erase(it);
  }
  if (!IsJavascriptAllowed()) {
    return;
  }

  base::DictValue res;
  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  if (!response_body.has_value()) {
    res.Set("ok", false);
    res.Set("error", loader ? net::ErrorToShortString(loader->NetError())
                            : "请求失败");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  auto parsed =
      base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  if (!parsed.has_value()) {
    res.Set("ok", false);
    res.Set("error", "壁纸响应格式无效");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  if (status_code < 200 || status_code >= 300) {
    const std::string* err_msg = parsed->FindString("error");
    res.Set("ok", false);
    res.Set("status", status_code);
    res.Set("error", err_msg ? *err_msg : "壁纸服务返回错误");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  if (cache_as_collections) {
    CollectionsCache& cache = GetCollectionsCache();
    cache.data = parsed->Clone();
    cache.fetched_at = base::TimeTicks::Now();
  }

  res.Set("ok", true);
  res.Set("data", std::move(*parsed));
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleGetAccountStatus(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  Profile* profile = GetProfileSafely(web_ui());
  auto* svc = browseokay::BrowseokayAccountService::GetInstance();
  base::DictValue res = svc->GetState(profile).ToDict();
  res.Set("ok", true);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleStartSignIn(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  Profile* profile = GetProfileSafely(web_ui());
  browseokay::BrowseokayAccountService::GetInstance()->StartSignIn(profile);
  base::DictValue res;
  res.Set("ok", true);
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleCloudFetch(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  StartCloudRequest(args[0].GetString(), "GET", "/state", std::nullopt);
}

void BrowseokayNtpHandler::HandleCloudPush(const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_dict()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  base::DictValue body;
  body.Set("payload", args[1].GetDict().Clone());
  double base_version = args.size() >= 3
                            ? args[2].GetIfDouble().value_or(0.0)
                            : 0.0;
  body.Set("base_version", static_cast<int>(base_version));
  body.Set("force", args.size() >= 4 && args[3].is_bool() && args[3].GetBool());
  body.Set("auto_backup_before_overwrite",
           args.size() >= 5 && args[4].is_bool() && args[4].GetBool());

  std::string serialized;
  if (!base::JSONWriter::Write(body, &serialized)) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", "云同步数据序列化失败");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }
  StartCloudRequest(callback_id, "PUT", "/state", std::move(serialized));
}

void BrowseokayNtpHandler::HandleListSnapshots(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  StartCloudRequest(args[0].GetString(), "GET", "/snapshots", std::nullopt);
}

void BrowseokayNtpHandler::HandleCreateSnapshot(const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  base::DictValue body;
  std::string kind =
      args.size() >= 2 && args[1].is_string() ? args[1].GetString() : "manual";
  if (kind != "manual" && kind != "auto") {
    kind = "manual";
  }
  body.Set("kind", kind);
  if (args.size() >= 3 && args[2].is_string()) {
    body.Set("label", args[2].GetString());
  }
  if (args.size() >= 4 && args[3].is_dict()) {
    body.Set("payload", args[3].GetDict().Clone());
  }
  std::string serialized;
  if (!base::JSONWriter::Write(body, &serialized)) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", "快照序列化失败");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }
  StartCloudRequest(callback_id, "POST", "/snapshots", std::move(serialized));
}

void BrowseokayNtpHandler::HandleRestoreSnapshot(const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  const std::string snapshot_id =
      base::EscapePath(args[1].GetString());
  if (snapshot_id.empty()) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", "无效的备份节点");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }
  StartCloudRequest(callback_id, "POST",
                    base::StrCat({"/snapshots/", snapshot_id, "/restore"}),
                    std::string("{}"));
}

void BrowseokayNtpHandler::StartCloudRequest(
    const std::string& callback_id,
    const std::string& method,
    const std::string& path,
    std::optional<std::string> body_json) {
  Profile* profile = GetProfileSafely(web_ui());
  auto* svc = browseokay::BrowseokayAccountService::GetInstance();
  if (!profile || !svc->IsSignedIn(profile)) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("status", 401);
    res.Set("error", "请先登录 Browseokay 账号");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }
  svc->GetBearerToken(
      profile,
      base::BindOnce(&BrowseokayNtpHandler::OnCloudTokenReady,
                     weak_factory_.GetWeakPtr(), callback_id, method, path,
                     std::move(body_json)));
}

void BrowseokayNtpHandler::OnCloudTokenReady(
    std::string callback_id,
    std::string method,
    std::string path,
    std::optional<std::string> body_json,
    std::string token) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  if (token.empty()) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("status", 401);
    res.Set("error", "账号登录凭证已过期，请重新登录");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  Profile* profile = GetProfileSafely(web_ui());
  content::StoragePartition* partition =
      profile ? profile->GetDefaultStoragePartition() : nullptr;
  auto factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  if (!factory) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", "网络服务不可用");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(base::StrCat({kNtpCloudBaseUrl, path}));
  req->method = method;
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader("Authorization", base::StrCat({"Bearer ", token}));
  req->headers.SetHeader("Accept", "application/json");

  auto loader = network::SimpleURLLoader::Create(std::move(req),
                                                 kNtpCloudSyncTrafficAnnotation);
  if (body_json.has_value()) {
    loader->AttachStringForUpload(*body_json, "application/json");
  }
  loader->SetAllowHttpErrorResults(true);
  loader->SetTimeoutDuration(base::Seconds(12));

  network::SimpleURLLoader* raw_loader = loader.get();
  active_loaders_[callback_id] = std::move(loader);
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokayNtpHandler::OnCloudJsonFetched,
                     weak_factory_.GetWeakPtr(), callback_id),
      kMaxCloudResponseBytes);
}

void BrowseokayNtpHandler::OnCloudJsonFetched(
    std::string callback_id,
    std::optional<std::string> response_body) {
  auto it = active_loaders_.find(callback_id);
  std::unique_ptr<network::SimpleURLLoader> loader;
  if (it != active_loaders_.end()) {
    loader = std::move(it->second);
    active_loaders_.erase(it);
  }
  if (!IsJavascriptAllowed()) {
    return;
  }

  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  base::DictValue res;
  res.Set("status", status_code);

  if (!response_body.has_value()) {
    res.Set("ok", false);
    res.Set("error", loader ? net::ErrorToShortString(loader->NetError())
                            : "云同步请求失败");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  auto parsed =
      base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  if (!parsed.has_value()) {
    res.Set("ok", false);
    res.Set("error", "云同步响应格式无效");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  if (status_code == 409) {
    res.Set("ok", false);
    res.Set("conflict", true);
    if (const base::DictValue* current = parsed->FindDict("current")) {
      res.Set("current", current->Clone());
    }
    res.Set("error", "version_conflict");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  if (status_code < 200 || status_code >= 300) {
    const std::string* err_msg = parsed->FindString("message");
    if (!err_msg) {
      err_msg = parsed->FindString("error");
    }
    res.Set("ok", false);
    res.Set("error", err_msg ? *err_msg : "云同步服务返回错误");
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
    return;
  }

  res.Set("ok", true);
  res.Set("data", std::move(*parsed));
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::HandleSaveLocalAsset(const base::ListValue& args) {
  if (args.size() < 3 || !args[0].is_string() || !args[1].is_string() ||
      !args[2].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string callback_id = args[0].GetString();
  const std::string kind = args[1].GetString();
  const std::string data_url = args[2].GetString();

  auto fail = [this, &callback_id](const char* msg) {
    base::DictValue res;
    res.Set("ok", false);
    res.Set("error", msg);
    ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
  };

  if (kind != "wallpaper" && kind != "icon") {
    fail("无效的资源类型");
    return;
  }
  Profile* profile = GetProfileSafely(web_ui());
  if (!profile) {
    fail("无法获取配置文件目录");
    return;
  }
  if (profile->IsOffTheRecord()) {
    fail("无痕模式下不支持保存本地资源");
    return;
  }
  if (!base::StartsWith(data_url, "data:image/",
                        base::CompareCase::INSENSITIVE_ASCII)) {
    fail("仅支持图片 Data URL");
    return;
  }
  const size_t comma_pos = data_url.find(',');
  if (comma_pos == std::string::npos) {
    fail("无效的图片编码");
    return;
  }
  const std::string_view full_view(data_url);
  const std::string_view header = full_view.substr(0, comma_pos);
  if (header.find(";base64") == std::string_view::npos) {
    fail("仅支持 Base64 编码图片");
    return;
  }
  const std::string_view b64 = full_view.substr(comma_pos + 1);
  const size_t max_bytes =
      kind == "icon" ? kMaxUploadedIconBytes : kMaxUploadedWallpaperBytes;
  if (b64.size() > (max_bytes * 4) / 3 + 64) {
    fail("图片体积过大");
    return;
  }
  std::string bytes;
  if (!base::Base64Decode(b64, &bytes, base::Base64DecodePolicy::kForgiving) ||
      bytes.empty()) {
    fail("图片解码失败");
    return;
  }
  if (bytes.size() > max_bytes) {
    fail("图片体积过大");
    return;
  }
  const std::string_view ext = DetectImageExtension(bytes);
  if (ext.empty()) {
    fail("仅支持 WebP / PNG / JPEG 图片");
    return;
  }

  const std::string filename =
      base::StrCat({"up_", ShortSha1Hex(bytes), ext});
  const std::string_view subdir = kind == "icon" ? "Icons" : "Wallpapers";
  const std::string_view url_prefix =
      kind == "icon" ? "icons/" : "wallpapers/";
  const std::string asset_url =
      base::StrCat({kBrowseokayAssetOrigin, url_prefix, filename});
  base::FilePath dir = GetBrowseokayAssetsDir(profile->GetPath(), subdir);

  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&WriteAssetFileOnBackground, std::move(dir), filename,
                     std::move(bytes), /*prune_cached_wallpapers=*/false),
      base::BindOnce(&BrowseokayNtpHandler::OnLocalAssetSaved,
                     weak_factory_.GetWeakPtr(), callback_id, asset_url));
}

void BrowseokayNtpHandler::OnLocalAssetSaved(std::string callback_id,
                                             std::string asset_url,
                                             bool ok) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  base::DictValue res;
  res.Set("ok", ok);
  if (ok) {
    res.Set("url", asset_url);
  } else {
    res.Set("error", "写入本地资源文件失败");
  }
  ResolveJavascriptCallback(base::Value(callback_id), std::move(res));
}

void BrowseokayNtpHandler::ReleaseOwnedWallpaperCacheUrls() {
  std::set<std::string>& in_flight = GetInFlightWallpaperUrls();
  for (const std::string& url : owned_wallpaper_cache_urls_) {
    in_flight.erase(url);
  }
  owned_wallpaper_cache_urls_.clear();
}

void BrowseokayNtpHandler::MaybeCacheActiveWallpaper(
    const base::DictValue& wallpaper_dict) {
  const std::string* wp_url = wallpaper_dict.FindString("url");
  if (!wp_url || wp_url->empty()) {
    return;
  }
  if (*wp_url == kDefaultWallpaperUrl) {
    ApplyCachedWallpaperLocalUrl(*wp_url, kDefaultWallpaperLocalUrl);
    return;
  }
  const std::string* local_url = wallpaper_dict.FindString("local_url");
  if (local_url && local_url->starts_with(kBrowseokayAssetOrigin)) {
    return;
  }
  if (!base::StartsWith(*wp_url, "https://",
                        base::CompareCase::INSENSITIVE_ASCII) &&
      !base::StartsWith(*wp_url, "http://",
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return;
  }
  Profile* profile = GetProfileSafely(web_ui());
  if (!profile || profile->IsOffTheRecord()) {
    return;
  }
  const std::string cache_key =
      base::StrCat({profile->GetPath().AsUTF8Unsafe(), "|", *wp_url});
  std::set<std::string>& in_flight = GetInFlightWallpaperUrls();
  if (in_flight.contains(cache_key)) {
    return;
  }
  in_flight.insert(cache_key);
  owned_wallpaper_cache_urls_.insert(cache_key);

  const std::string prefix = base::StrCat({"wp_", ShortSha1Hex(*wp_url)});
  base::FilePath dir = GetBrowseokayAssetsDir(profile->GetPath(), "Wallpapers");
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(&FindExistingCachedWallpaper, std::move(dir), prefix),
      base::BindOnce(&BrowseokayNtpHandler::OnCachedWallpaperChecked,
                     weak_factory_.GetWeakPtr(), cache_key, *wp_url));
}

void BrowseokayNtpHandler::OnCachedWallpaperChecked(
    std::string cache_key,
    std::string url,
    std::string existing_filename) {
  if (!existing_filename.empty()) {
    GetInFlightWallpaperUrls().erase(cache_key);
    owned_wallpaper_cache_urls_.erase(cache_key);
    if (IsJavascriptAllowed()) {
      ApplyCachedWallpaperLocalUrl(
          url, base::StrCat({kBrowseokayAssetOrigin, "wallpapers/",
                             existing_filename}));
    }
    return;
  }
  Profile* profile = GetProfileSafely(web_ui());
  content::StoragePartition* partition =
      profile ? profile->GetDefaultStoragePartition() : nullptr;
  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  if (!profile || profile->IsOffTheRecord() || !IsJavascriptAllowed() ||
      !url_loader_factory) {
    GetInFlightWallpaperUrls().erase(cache_key);
    owned_wallpaper_cache_urls_.erase(cache_key);
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(url);
  if (!request->url.is_valid()) {
    GetInFlightWallpaperUrls().erase(cache_key);
    owned_wallpaper_cache_urls_.erase(cache_key);
    return;
  }
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  const std::string prefix = base::StrCat({"wp_", ShortSha1Hex(url)});
  const std::string loader_key = base::StrCat({"wp_cache:", prefix});
  auto loader = network::SimpleURLLoader::Create(
      std::move(request), kWallpapersTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(25));
  network::SimpleURLLoader* raw_loader = loader.get();
  active_loaders_[loader_key] = std::move(loader);

  raw_loader->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&BrowseokayNtpHandler::OnOnlineWallpaperDownloaded,
                     weak_factory_.GetWeakPtr(), cache_key, url, prefix),
      kMaxOnlineWallpaperBytes);
}

void BrowseokayNtpHandler::OnOnlineWallpaperDownloaded(
    std::string cache_key,
    std::string url,
    std::string prefix,
    std::optional<std::string> body) {
  active_loaders_.erase(base::StrCat({"wp_cache:", prefix}));
  Profile* profile = GetProfileSafely(web_ui());
  if (!profile || profile->IsOffTheRecord() || !IsJavascriptAllowed() ||
      !body.has_value() || body->empty()) {
    GetInFlightWallpaperUrls().erase(cache_key);
    owned_wallpaper_cache_urls_.erase(cache_key);
    return;
  }
  const std::string_view ext = DetectImageExtension(*body);
  if (ext.empty()) {
    GetInFlightWallpaperUrls().erase(cache_key);
    owned_wallpaper_cache_urls_.erase(cache_key);
    return;
  }
  const std::string filename = base::StrCat({prefix, ext});
  const std::string local_url =
      base::StrCat({kBrowseokayAssetOrigin, "wallpapers/", filename});
  base::FilePath dir = GetBrowseokayAssetsDir(profile->GetPath(), "Wallpapers");
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(&WriteAssetFileOnBackground, std::move(dir), filename,
                     std::move(*body), /*prune_cached_wallpapers=*/true),
      base::BindOnce(&BrowseokayNtpHandler::OnOnlineWallpaperWritten,
                     weak_factory_.GetWeakPtr(), cache_key, url, local_url));
}

void BrowseokayNtpHandler::OnOnlineWallpaperWritten(std::string cache_key,
                                                    std::string url,
                                                    std::string local_url,
                                                    bool ok) {
  GetInFlightWallpaperUrls().erase(cache_key);
  owned_wallpaper_cache_urls_.erase(cache_key);
  if (ok && IsJavascriptAllowed()) {
    ApplyCachedWallpaperLocalUrl(url, local_url);
  }
}

void BrowseokayNtpHandler::ApplyCachedWallpaperLocalUrl(
    const std::string& url,
    const std::string& local_url) {
  Profile* profile = GetProfileSafely(web_ui());
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (!prefs || !prefs->HasPrefPath(browseokay::kNtpWallpaperJsonPref)) {
    return;
  }
  const std::string& wallpaper_json =
      prefs->GetString(browseokay::kNtpWallpaperJsonPref);
  if (wallpaper_json.empty()) {
    return;
  }
  auto parsed = base::JSONReader::ReadDict(wallpaper_json, base::JSON_PARSE_RFC);
  if (!parsed.has_value()) {
    return;
  }
  const std::string* current_url = parsed->FindString("url");
  if (!current_url || *current_url != url) {
    return;
  }
  const std::string* existing_local = parsed->FindString("local_url");
  if (existing_local && *existing_local == local_url) {
    return;
  }
  parsed->Set("local_url", local_url);
  std::string serialized;
  if (!base::JSONWriter::Write(*parsed, &serialized)) {
    return;
  }
  is_saving_ = true;
  prefs->SetString(browseokay::kNtpWallpaperJsonPref, serialized);
  is_saving_ = false;
  NotifyStateChanged();
}

void InstallBrowseokayIconRequestFilter(Profile* profile,
                                        content::WebUIDataSource* source) {
  if (!profile || !source) {
    return;
  }
  content::StoragePartition* partition = profile->GetDefaultStoragePartition();
  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  content::URLDataSource::Add(
      profile, std::make_unique<BrowseokayAssetSource>(profile->GetPath()));
  if (!url_loader_factory) {
    return;
  }
  source->SetRequestFilter(
      base::BindRepeating([](const std::string& path) {
        const std::string_view clean = StripQueryAndLeadingSlash(path);
        return clean.starts_with("bo-icon/simple/") ||
               clean.starts_with("bo-icon/lobe/");
      }),
      base::BindRepeating(&HandleBrowseokayIconRequest,
                          std::move(url_loader_factory)));
}
