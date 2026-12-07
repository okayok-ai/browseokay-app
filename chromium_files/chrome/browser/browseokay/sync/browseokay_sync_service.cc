// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/sync/browseokay_sync_service.h"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/system/sys_info.h"
#include "base/time/time.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/reading_list/reading_list_model_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/pref_names.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/prefs/pref_service.h"
#include "components/reading_list/core/reading_list_entry.h"
#include "components/reading_list/core/reading_list_model.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/manifest.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

constexpr char kSyncApiUrl[] = "https://browseokay.okayok.ai/api/sync";
constexpr int kMaxBookmarksExported = 5000;
constexpr int kMaxHistoryItems = 300;
constexpr int kMaxReadingListItems = 1000;

constexpr net::NetworkTrafficAnnotationTag kSyncTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_cloud_sync", R"(
      semantics {
        sender: "Browseokay Cloud Sync"
        description:
          "Synchronizes bookmarks, history, tabs, reading list, settings, "
          "and extension metadata with the signed-in Browseokay account."
        trigger:
          "User signs in, toggles sync types, clicks Sync now, or periodic timer."
        data:
          "Browser sync JSON payloads authenticated via bearer token."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting:
          "Controlled per data type in chrome://settings/account."
      })");

std::string CurrentIsoUtcString() {
  base::Time::Exploded e;
  base::Time::Now().UTCExplode(&e);
  return base::StringPrintf("%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", e.year,
                            e.month, e.day_of_month, e.hour, e.minute, e.second,
                            e.millisecond);
}

PrefService* LocalState() {
  return g_browser_process ? g_browser_process->local_state() : nullptr;
}

Profile* ResolveTargetProfile(Profile* profile) {
  if (profile) {
    return profile->GetOriginalProfile();
  }
  return ProfileManager::GetLastUsedProfileIfLoaded();
}

std::string ProfileIdFor(Profile* profile) {
  Profile* resolved = ResolveTargetProfile(profile);
  return resolved ? resolved->GetPath().BaseName().AsUTF8Unsafe()
                  : std::string();
}

PrefService* ProfilePrefs(Profile* profile) {
  Profile* resolved = ResolveTargetProfile(profile);
  if (!resolved) {
    return nullptr;
  }
  EnsureProfileAccountMigrated(resolved);
  return resolved->GetPrefs();
}

bool ReadBoolPref(Profile* profile, const char* key, bool fallback = true) {
  PrefService* prefs = ProfilePrefs(profile);
  return prefs && prefs->FindPreference(key) ? prefs->GetBoolean(key) : fallback;
}

std::string ReadStringPref(Profile* profile, const char* key) {
  PrefService* prefs = ProfilePrefs(profile);
  return prefs && prefs->FindPreference(key) ? prefs->GetString(key)
                                             : std::string();
}

void WriteStringPref(Profile* profile,
                     const char* key,
                     const std::string& val) {
  PrefService* prefs = ProfilePrefs(profile);
  if (prefs && prefs->FindPreference(key)) {
    prefs->SetString(key, val);
  }
}

scoped_refptr<network::SharedURLLoaderFactory> UrlLoaderFactoryFor(
    Profile* profile) {
  Profile* resolved = ResolveTargetProfile(profile);
  if (resolved && resolved->GetDefaultStoragePartition()) {
    return resolved->GetDefaultStoragePartition()
        ->GetURLLoaderFactoryForBrowserProcess();
  }
  return nullptr;
}

SyncCounts ReadStoredCounts(Profile* profile) {
  SyncCounts counts;
  const std::string raw = ReadStringPref(profile, kSyncCountsJsonPref);
  if (raw.empty()) {
    return counts;
  }
  std::optional<base::Value> parsed =
      base::JSONReader::Read(raw, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    return counts;
  }
  const base::DictValue& d = parsed->GetDict();
  counts.bookmarks = d.FindInt("bookmarks").value_or(0);
  counts.history = d.FindInt("history").value_or(0);
  counts.tabs = d.FindInt("tabs").value_or(0);
  counts.reading_list = d.FindInt("readingList").value_or(0);
  counts.settings = d.FindInt("settings").value_or(0);
  counts.extensions = d.FindInt("extensions").value_or(0);
  return counts;
}

void WriteStoredCounts(Profile* profile, const SyncCounts& counts) {
  base::DictValue d;
  d.Set("bookmarks", counts.bookmarks);
  d.Set("history", counts.history);
  d.Set("tabs", counts.tabs);
  d.Set("readingList", counts.reading_list);
  d.Set("settings", counts.settings);
  d.Set("extensions", counts.extensions);
  std::string json;
  if (base::JSONWriter::Write(d, &json)) {
    WriteStringPref(profile, kSyncCountsJsonPref, json);
  }
}

void CollectBookmarkChildren(const bookmarks::BookmarkNode* parent,
                             base::ListValue* out,
                             int* total_count) {
  if (!parent || !out) {
    return;
  }
  for (const auto& child : parent->children()) {
    if (*total_count >= kMaxBookmarksExported) {
      return;
    }
    if (child->is_folder()) {
      base::DictValue folder;
      folder.Set("folder", true);
      folder.Set("title", base::UTF16ToUTF8(child->GetTitle()));
      base::ListValue sub;
      CollectBookmarkChildren(child.get(), &sub, total_count);
      folder.Set("children", std::move(sub));
      out->Append(std::move(folder));
    } else if (child->is_url()) {
      base::DictValue item;
      item.Set("folder", false);
      item.Set("title", base::UTF16ToUTF8(child->GetTitle()));
      item.Set("url", child->url().spec());
      out->Append(std::move(item));
      ++(*total_count);
    }
  }
}

const bookmarks::BookmarkNode* FindSubfolderByTitle(
    const bookmarks::BookmarkNode* parent,
    const std::u16string& title) {
  for (const auto& child : parent->children()) {
    if (child->is_folder() && child->GetTitle() == title) {
      return child.get();
    }
  }
  return nullptr;
}

bool ContainsBookmarkUrlInFolder(const bookmarks::BookmarkNode* parent,
                                 const GURL& url) {
  for (const auto& child : parent->children()) {
    if (child->is_url() && child->url() == url) {
      return true;
    }
  }
  return false;
}

void MergeBookmarkList(bookmarks::BookmarkModel* model,
                       const bookmarks::BookmarkNode* parent,
                       const base::ListValue& items) {
  if (!model || !parent) {
    return;
  }
  for (const base::Value& v : items) {
    const base::DictValue* dict = v.GetIfDict();
    if (!dict) {
      continue;
    }
    const bool is_folder = dict->FindBool("folder").value_or(false);
    const std::string* title_str = dict->FindString("title");
    const std::u16string title =
        title_str ? base::UTF8ToUTF16(*title_str) : std::u16string();
    if (is_folder) {
      const bookmarks::BookmarkNode* target =
          FindSubfolderByTitle(parent, title);
      if (!target) {
        target = model->AddFolder(parent, parent->children().size(), title);
      }
      if (const base::ListValue* children = dict->FindList("children")) {
        MergeBookmarkList(model, target, *children);
      }
    } else {
      const std::string* url_str = dict->FindString("url");
      if (!url_str) {
        continue;
      }
      GURL url(*url_str);
      if (!url.is_valid()) {
        continue;
      }
      if (!ContainsBookmarkUrlInFolder(parent, url)) {
        model->AddURL(parent, parent->children().size(), title, url);
      }
    }
  }
}

base::ListValue CollectOpenTabsList(Profile* profile) {
  base::ListValue tabs;
  std::set<std::string> seen;
  GlobalBrowserCollection::GetInstance()->ForEach(
      [&](BrowserWindowInterface* browser) {
        if (!browser || browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
          return true;
        }
        if (profile && browser->GetProfile() &&
            browser->GetProfile()->GetOriginalProfile() !=
                profile->GetOriginalProfile()) {
          return true;
        }
        TabStripModel* strip = browser->GetTabStripModel();
        if (!strip) {
          return true;
        }
        for (int i = 0; i < strip->count(); ++i) {
          content::WebContents* wc = strip->GetWebContentsAt(i);
          if (!wc) {
            continue;
          }
          const GURL& url = wc->GetVisibleURL();
          if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
            continue;
          }
          if (!seen.insert(url.spec()).second) {
            continue;
          }
          base::DictValue tab;
          tab.Set("url", url.spec());
          tab.Set("title", base::UTF16ToUTF8(wc->GetTitle()));
          tabs.Append(std::move(tab));
          if (tabs.size() >= 100) {
            return false;
          }
        }
        return true;
      });
  return tabs;
}

base::DictValue CollectReadingListPayload(Profile* profile, int* count) {
  base::DictValue payload;
  base::ListValue entries;
  *count = 0;
  ReadingListModel* model =
      ReadingListModelFactory::GetForBrowserContext(profile);
  if (model && model->loaded()) {
    for (const GURL& url : model->GetKeys()) {
      if (*count >= kMaxReadingListItems) {
        break;
      }
      scoped_refptr<const ReadingListEntry> entry = model->GetEntryByURL(url);
      if (!entry) {
        continue;
      }
      base::DictValue item;
      item.Set("url", url.spec());
      item.Set("title", entry->Title());
      item.Set("read", entry->IsRead());
      entries.Append(std::move(item));
      ++(*count);
    }
  }
  payload.Set("entries", std::move(entries));
  return payload;
}

base::DictValue CollectSettingsPayload(Profile* profile, int* count) {
  base::DictValue payload;
  base::DictValue local_state;
  int n = 0;
  if (PrefService* ls = LocalState()) {
    for (const char* key :
         {kAmbientEffectsEnabledPref, kAgentSpriteEnabledPref,
          kAgentCursorFloatEnabledPref, kTaskRingSpinEnabledPref,
          kGlassFrameEnabledPref}) {
      local_state.Set(key, ls->GetBoolean(key));
      ++n;
    }
  }
  base::DictValue profile_prefs;
  if (profile && profile->GetPrefs()) {
    PrefService* ps = profile->GetPrefs();
    profile_prefs.Set(bookmarks::prefs::kShowBookmarkBar,
                      ps->GetBoolean(bookmarks::prefs::kShowBookmarkBar));
    profile_prefs.Set(prefs::kHomePageIsNewTabPage,
                      ps->GetBoolean(prefs::kHomePageIsNewTabPage));
    profile_prefs.Set(prefs::kHomePage, ps->GetString(prefs::kHomePage));
    profile_prefs.Set(prefs::kRestoreOnStartup,
                      ps->GetInteger(prefs::kRestoreOnStartup));
    n += 4;
  }
  payload.Set("localState", std::move(local_state));
  payload.Set("profilePrefs", std::move(profile_prefs));
  *count = n;
  return payload;
}

base::DictValue CollectExtensionsPayload(Profile* profile, int* count) {
  base::DictValue payload;
  base::ListValue items;
  *count = 0;
  if (extensions::ExtensionRegistry* reg =
          extensions::ExtensionRegistry::Get(profile)) {
    auto append_set = [&](const extensions::ExtensionSet& set, bool enabled) {
      for (const scoped_refptr<const extensions::Extension>& ext : set) {
        if (!ext ||
            extensions::Manifest::IsComponentLocation(ext->location())) {
          continue;
        }
        base::DictValue item;
        item.Set("id", ext->id());
        item.Set("name", ext->name());
        item.Set("version", ext->VersionString());
        item.Set("enabled", enabled);
        items.Append(std::move(item));
        ++(*count);
      }
    };
    append_set(reg->enabled_extensions(), true);
    append_set(reg->disabled_extensions(), false);
  }
  payload.Set("items", std::move(items));
  return payload;
}

bool ExtractHttpStatus(const network::SimpleURLLoader* loader, int* code) {
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    *code = loader->ResponseInfo()->headers->response_code();
    return true;
  }
  return false;
}

}  // namespace

base::DictValue SyncState::ToDict() const {
  base::DictValue d;
  d.Set("syncing", syncing);
  d.Set("profileId", profile_id);
  d.Set("lastSyncedAt", last_synced_at);
  d.Set("lastError", last_error);
  d.Set("bookmarksEnabled", bookmarks_enabled);
  d.Set("historyEnabled", history_enabled);
  d.Set("readingListEnabled", reading_list_enabled);
  d.Set("settingsEnabled", settings_enabled);
  d.Set("extensionsEnabled", extensions_enabled);
  base::DictValue c;
  c.Set("bookmarks", counts.bookmarks);
  c.Set("history", counts.history);
  c.Set("tabs", counts.tabs);
  c.Set("readingList", counts.reading_list);
  c.Set("settings", counts.settings);
  c.Set("extensions", counts.extensions);
  d.Set("counts", std::move(c));
  return d;
}

// static
BrowseokaySyncService* BrowseokaySyncService::GetInstance() {
  static base::NoDestructor<BrowseokaySyncService> instance;
  return instance.get();
}

BrowseokaySyncService::ProfileSyncRuntime::ProfileSyncRuntime() = default;
BrowseokaySyncService::ProfileSyncRuntime::~ProfileSyncRuntime() = default;
BrowseokaySyncService::ProfileSyncRuntime::ProfileSyncRuntime(
    ProfileSyncRuntime&&) = default;
BrowseokaySyncService::ProfileSyncRuntime&
BrowseokaySyncService::ProfileSyncRuntime::operator=(ProfileSyncRuntime&&) =
    default;

BrowseokaySyncService::BrowseokaySyncService() = default;
BrowseokaySyncService::~BrowseokaySyncService() = default;

void BrowseokaySyncService::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void BrowseokaySyncService::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

uint64_t BrowseokaySyncService::CurrentGeneration(Profile* profile) const {
  const std::string pid = ProfileIdFor(profile);
  auto it = runtime_by_profile_.find(pid);
  return it != runtime_by_profile_.end() ? it->second.generation : 0;
}

bool BrowseokaySyncService::IsStaleGeneration(Profile* profile,
                                              uint64_t gen) const {
  return CurrentGeneration(profile) != gen;
}

SyncState BrowseokaySyncService::GetState(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  SyncState s;
  s.profile_id = ProfileIdFor(target);
  if (!target) {
    return s;
  }
  auto it = runtime_by_profile_.find(s.profile_id);
  s.syncing = it != runtime_by_profile_.end() && it->second.syncing;
  s.last_synced_at = ReadStringPref(target, kSyncLastSyncedAtPref);
  s.last_error = ReadStringPref(target, kSyncLastErrorPref);
  s.bookmarks_enabled = ReadBoolPref(target, kSyncBookmarksEnabledPref, true);
  s.history_enabled = ReadBoolPref(target, kSyncHistoryEnabledPref, true);
  s.reading_list_enabled =
      ReadBoolPref(target, kSyncReadingListEnabledPref, true);
  s.settings_enabled = ReadBoolPref(target, kSyncSettingsEnabledPref, true);
  s.extensions_enabled = ReadBoolPref(target, kSyncExtensionsEnabledPref, true);
  s.counts = ReadStoredCounts(target);
  return s;
}

void BrowseokaySyncService::NotifyObservers(Profile* profile) {
  const SyncState state = GetState(profile);
  for (Observer& obs : observers_) {
    obs.OnSyncStateChanged(state);
  }
}

void BrowseokaySyncService::SetDataTypeEnabled(Profile* profile,
                                               const std::string& type,
                                               bool enabled) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const char* pref_key = nullptr;
  if (type == "bookmarks") {
    pref_key = kSyncBookmarksEnabledPref;
  } else if (type == "history") {
    pref_key = kSyncHistoryEnabledPref;
  } else if (type == "readingList" || type == "reading_list") {
    pref_key = kSyncReadingListEnabledPref;
  } else if (type == "settings") {
    pref_key = kSyncSettingsEnabledPref;
  } else if (type == "extensions") {
    pref_key = kSyncExtensionsEnabledPref;
  }
  if (!pref_key) {
    return;
  }
  if (PrefService* prefs = ProfilePrefs(target);
      prefs && prefs->FindPreference(pref_key)) {
    prefs->SetBoolean(pref_key, enabled);
  }
  NotifyObservers(target);
  if (enabled && AccountSignedIn(target)) {
    SyncNow(target);
  }
}

void BrowseokaySyncService::OnSignedIn(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  EnsurePeriodicSync(profile);
  SyncNow(profile);
}

void BrowseokaySyncService::OnSignedOut(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  if (rt.periodic_timer) {
    rt.periodic_timer->Stop();
  }
  ++rt.generation;
  rt.syncing = false;
  WriteStringPref(target, kSyncLastSyncedAtPref, "");
  WriteStringPref(target, kSyncLastErrorPref, "");
  WriteStringPref(target, kSyncCountsJsonPref, "{}");
  NotifyObservers(target);
}

void BrowseokaySyncService::EnsurePeriodicSync(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !AccountSignedIn(target)) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  if (!rt.periodic_timer) {
    rt.periodic_timer = std::make_unique<base::RepeatingTimer>();
  }
  if (!rt.periodic_timer->IsRunning()) {
    rt.periodic_timer->Start(
        FROM_HERE, base::Minutes(10),
        base::BindRepeating(
            [](BrowseokaySyncService* self, base::WeakPtr<Profile> weak_prof) {
              if (weak_prof && AccountSignedIn(weak_prof.get())) {
                self->SyncNow(weak_prof.get());
              }
            },
            base::Unretained(this), target->GetWeakPtr()));
  }
}

void BrowseokaySyncService::SyncNow(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !AccountSignedIn(target)) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  if (rt.syncing) {
    return;
  }
  rt.syncing = true;
  WriteStringPref(target, kSyncLastErrorPref, "");
  NotifyObservers(target);

  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target, base::BindOnce(&BrowseokaySyncService::DoSyncWithToken,
                             weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                             rt.generation));
}

void BrowseokaySyncService::DoSyncWithToken(base::WeakPtr<Profile> profile,
                                            uint64_t generation,
                                            std::string token) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile.get());
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  if (token.empty()) {
    FinishWithError(resolved, "请重新登录 Browseokay 账号后再同步");
    return;
  }
  auto factory = UrlLoaderFactoryFor(resolved);
  if (!factory) {
    FinishWithError(resolved, "网络服务暂不可用");
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(std::string(kSyncApiUrl) + "?includePayload=1");
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kSyncTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(20));
  auto* raw = loader.get();
  raw->DownloadToStringOfUnboundedSizeUntilCrashAndDie(
      factory.get(),
      base::BindOnce(&BrowseokaySyncService::OnPullResponse,
                     weak_factory_.GetWeakPtr(), resolved->GetWeakPtr(),
                     generation, std::move(token), std::move(loader)));
}

void BrowseokaySyncService::OnPullResponse(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    std::string token,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile.get());
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  int http_status = 0;
  ExtractHttpStatus(loader.get(), &http_status);
  if (!body || http_status != net::HTTP_OK) {
    FinishWithError(resolved, "拉取云端同步数据失败");
    return;
  }

  std::optional<base::Value> parsed =
      base::JSONReader::Read(*body, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    FinishWithError(resolved, "云端同步数据格式异常");
    return;
  }
  const base::DictValue& root = parsed->GetDict();
  if (root.FindInt("code").value_or(-1) != 0) {
    const std::string* msg = root.FindString("message");
    FinishWithError(resolved, msg ? *msg : "同步接口返回错误");
    return;
  }

  if (const base::DictValue* data = root.FindDict("data")) {
    if (const base::DictValue* items = data->FindDict("items")) {
      MergeRemotePayload(resolved, *items);
    }
  }

  CollectAndPush(resolved, generation, std::move(token));
}

void BrowseokaySyncService::MergeRemotePayload(Profile* profile,
                                               const base::DictValue& items) {
  const SyncState state = GetState(profile);

  if (state.bookmarks_enabled) {
    if (const base::DictValue* entry = items.FindDict("bookmarks")) {
      if (const base::DictValue* payload = entry->FindDict("payload")) {
        bookmarks::BookmarkModel* model =
            BookmarkModelFactory::GetForBrowserContext(profile);
        if (model && model->loaded()) {
          if (const base::ListValue* bar = payload->FindList("bar")) {
            MergeBookmarkList(model, model->bookmark_bar_node(), *bar);
          }
          if (const base::ListValue* other = payload->FindList("other")) {
            MergeBookmarkList(model, model->other_node(), *other);
          }
        }
      }
    }
  }

  if (state.history_enabled) {
    if (const base::DictValue* entry = items.FindDict("history")) {
      if (const base::DictValue* payload = entry->FindDict("payload")) {
        if (history::HistoryService* hs = HistoryServiceFactory::GetForProfile(
                profile, ServiceAccessType::EXPLICIT_ACCESS)) {
          auto merge_list = [&](const base::ListValue* list) {
            if (!list) {
              return;
            }
            for (const base::Value& v : *list) {
              const base::DictValue* d = v.GetIfDict();
              if (!d) {
                continue;
              }
              const std::string* url_str = d->FindString("url");
              if (!url_str) {
                continue;
              }
              GURL url(*url_str);
              if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
                continue;
              }
              double visit_ms = d->FindDouble("lastVisitMs").value_or(0.0);
              base::Time visit_time =
                  visit_ms > 0.0
                      ? base::Time::FromMillisecondsSinceUnixEpoch(visit_ms)
                      : base::Time::Now();
              hs->AddPage(url, visit_time, history::SOURCE_SYNCED);
              if (const std::string* title = d->FindString("title");
                  title && !title->empty()) {
                hs->SetPageTitle(url, base::UTF8ToUTF16(*title));
              }
            }
          };
          merge_list(payload->FindList("history"));
        }
      }
    }
  }

  if (state.reading_list_enabled) {
    if (const base::DictValue* entry = items.FindDict("reading_list")) {
      if (const base::DictValue* payload = entry->FindDict("payload")) {
        ReadingListModel* model =
            ReadingListModelFactory::GetForBrowserContext(profile);
        if (model && model->loaded()) {
          if (const base::ListValue* entries = payload->FindList("entries")) {
            for (const base::Value& v : *entries) {
              const base::DictValue* d = v.GetIfDict();
              if (!d) {
                continue;
              }
              const std::string* url_str = d->FindString("url");
              if (!url_str) {
                continue;
              }
              GURL url(*url_str);
              if (!model->IsUrlSupported(url)) {
                continue;
              }
              if (!model->GetEntryByURL(url)) {
                const std::string* title = d->FindString("title");
                model->AddOrReplaceEntry(
                    url, title ? *title : std::string(),
                    reading_list::ADDED_VIA_SYNC, std::nullopt, std::nullopt);
                if (d->FindBool("read").value_or(false)) {
                  model->SetReadStatusIfExists(url, true);
                }
              }
            }
          }
        }
      }
    }
  }

  if (state.settings_enabled) {
    if (const base::DictValue* entry = items.FindDict("settings")) {
      const std::string* remote_updated = entry->FindString("updatedAt");
      const bool should_apply_remote =
          state.last_synced_at.empty() ||
          (remote_updated && *remote_updated > state.last_synced_at);
      if (should_apply_remote) {
        if (const base::DictValue* payload = entry->FindDict("payload")) {
          if (PrefService* ls = LocalState()) {
            if (const base::DictValue* local_state =
                    payload->FindDict("localState")) {
              for (const char* key :
                   {kAmbientEffectsEnabledPref, kAgentSpriteEnabledPref,
                    kAgentCursorFloatEnabledPref, kTaskRingSpinEnabledPref,
                    kGlassFrameEnabledPref}) {
                if (std::optional<bool> v = local_state->FindBool(key)) {
                  ls->SetBoolean(key, *v);
                }
              }
            }
          }
          if (PrefService* ps = profile->GetPrefs()) {
            if (const base::DictValue* profile_prefs =
                    payload->FindDict("profilePrefs")) {
              if (std::optional<bool> v =
                      profile_prefs->FindBool(bookmarks::prefs::kShowBookmarkBar)) {
                ps->SetBoolean(bookmarks::prefs::kShowBookmarkBar, *v);
              }
              if (std::optional<bool> v =
                      profile_prefs->FindBool(prefs::kHomePageIsNewTabPage)) {
                ps->SetBoolean(prefs::kHomePageIsNewTabPage, *v);
              }
              if (const std::string* hp =
                      profile_prefs->FindString(prefs::kHomePage)) {
                ps->SetString(prefs::kHomePage, *hp);
              }
              if (std::optional<int> ros =
                      profile_prefs->FindInt(prefs::kRestoreOnStartup)) {
                ps->SetInteger(prefs::kRestoreOnStartup, *ros);
              }
            }
          }
        }
      }
    }
  }
}

void BrowseokaySyncService::CollectAndPush(Profile* profile,
                                           uint64_t generation,
                                           std::string token) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  const SyncState state = GetState(profile);
  SyncCounts counts = state.counts;
  base::DictValue types_payload;

  if (state.bookmarks_enabled) {
    base::DictValue b_payload;
    base::ListValue bar;
    base::ListValue other;
    int total = 0;
    bookmarks::BookmarkModel* model =
        BookmarkModelFactory::GetForBrowserContext(profile);
    if (model && model->loaded()) {
      CollectBookmarkChildren(model->bookmark_bar_node(), &bar, &total);
      CollectBookmarkChildren(model->other_node(), &other, &total);
    }
    b_payload.Set("bar", std::move(bar));
    b_payload.Set("other", std::move(other));
    counts.bookmarks = total;

    base::DictValue entry;
    entry.Set("payload", std::move(b_payload));
    entry.Set("itemCount", total);
    types_payload.Set("bookmarks", std::move(entry));
  }

  if (state.reading_list_enabled) {
    int rl_count = 0;
    base::DictValue rl_payload = CollectReadingListPayload(profile, &rl_count);
    counts.reading_list = rl_count;

    base::DictValue entry;
    entry.Set("payload", std::move(rl_payload));
    entry.Set("itemCount", rl_count);
    types_payload.Set("reading_list", std::move(entry));
  }

  if (state.settings_enabled) {
    int s_count = 0;
    base::DictValue s_payload = CollectSettingsPayload(profile, &s_count);
    counts.settings = s_count;

    base::DictValue entry;
    entry.Set("payload", std::move(s_payload));
    entry.Set("itemCount", s_count);
    types_payload.Set("settings", std::move(entry));
  }

  if (state.extensions_enabled) {
    int e_count = 0;
    base::DictValue e_payload = CollectExtensionsPayload(profile, &e_count);
    counts.extensions = e_count;

    base::DictValue entry;
    entry.Set("payload", std::move(e_payload));
    entry.Set("itemCount", e_count);
    types_payload.Set("extensions", std::move(entry));
  }

  if (state.history_enabled) {
    base::ListValue open_tabs = CollectOpenTabsList(profile);
    counts.tabs = static_cast<int>(open_tabs.size());
    history::HistoryService* hs = HistoryServiceFactory::GetForProfile(
        profile, ServiceAccessType::EXPLICIT_ACCESS);
    if (hs) {
      history::QueryOptions opts;
      opts.max_count = kMaxHistoryItems;
      hs->QueryHistory(
          std::u16string(), opts,
          base::BindOnce(&BrowseokaySyncService::OnHistoryQueried,
                         weak_factory_.GetWeakPtr(), profile->GetWeakPtr(),
                         generation, std::move(token), std::move(types_payload),
                         counts, std::move(open_tabs)),
          &history_task_tracker_);
      return;
    }

    base::DictValue h_payload;
    h_payload.Set("history", base::ListValue());
    h_payload.Set("tabs", std::move(open_tabs));
    counts.history = 0;

    base::DictValue entry;
    entry.Set("payload", std::move(h_payload));
    entry.Set("itemCount", counts.tabs);
    types_payload.Set("history", std::move(entry));
  }

  if (types_payload.empty()) {
    runtime_by_profile_[ProfileIdFor(profile)].syncing = false;
    WriteStoredCounts(profile, counts);
    WriteStringPref(profile, kSyncLastSyncedAtPref, CurrentIsoUtcString());
    WriteStringPref(profile, kSyncLastErrorPref, "");
    NotifyObservers(profile);
    return;
  }

  SendPutRequest(profile, generation, std::move(token),
                 std::move(types_payload), counts);
}

void BrowseokaySyncService::OnHistoryQueried(base::WeakPtr<Profile> profile,
                                             uint64_t generation,
                                             std::string token,
                                             base::DictValue types_payload,
                                             SyncCounts counts,
                                             base::ListValue open_tabs,
                                             history::QueryResults results) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile.get());
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  base::ListValue history_list;
  for (const auto& row : results) {
    if (!row.url().is_valid() || !row.url().SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    base::DictValue item;
    item.Set("url", row.url().spec());
    item.Set("title", base::UTF16ToUTF8(row.title()));
    item.Set("lastVisitMs", row.visit_time().InMillisecondsFSinceUnixEpoch());
    history_list.Append(std::move(item));
  }
  counts.history = static_cast<int>(history_list.size());

  base::DictValue h_payload;
  h_payload.Set("history", std::move(history_list));
  h_payload.Set("tabs", std::move(open_tabs));

  base::DictValue entry;
  entry.Set("payload", std::move(h_payload));
  entry.Set("itemCount", counts.history + counts.tabs);
  types_payload.Set("history", std::move(entry));

  SendPutRequest(resolved, generation, std::move(token),
                 std::move(types_payload), counts);
}

void BrowseokaySyncService::SendPutRequest(Profile* profile,
                                           uint64_t generation,
                                           std::string token,
                                           base::DictValue types_payload,
                                           SyncCounts counts) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile);
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  auto factory = UrlLoaderFactoryFor(resolved);
  if (!factory) {
    FinishWithError(resolved, "网络服务暂不可用");
    return;
  }

  base::DictValue body;
  body.Set("deviceName", base::SysInfo::HardwareModelName());
  body.Set("types", std::move(types_payload));
  std::string body_json;
  if (!base::JSONWriter::Write(body, &body_json)) {
    FinishWithError(resolved, "序列化同步数据失败");
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kSyncApiUrl);
  request->method = "PUT";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kSyncTrafficAnnotation);
  loader->AttachStringForUpload(body_json, "application/json");
  loader->SetTimeoutDuration(base::Seconds(25));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokaySyncService::OnPushResponse,
                     weak_factory_.GetWeakPtr(), resolved->GetWeakPtr(),
                     generation, counts, std::move(loader)),
      1024 * 1024);
}

void BrowseokaySyncService::OnPushResponse(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    SyncCounts counts,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile.get());
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  int http_status = 0;
  ExtractHttpStatus(loader.get(), &http_status);
  if (!body || http_status != net::HTTP_OK) {
    FinishWithError(resolved, "上传云端同步数据失败");
    return;
  }

  std::optional<base::Value> parsed =
      base::JSONReader::Read(*body, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    FinishWithError(resolved, "同步响应解析失败");
    return;
  }
  const base::DictValue& root = parsed->GetDict();
  if (root.FindInt("code").value_or(-1) != 0) {
    const std::string* msg = root.FindString("message");
    FinishWithError(resolved, msg ? *msg : "上传同步失败");
    return;
  }

  std::string synced_at = CurrentIsoUtcString();
  if (const base::DictValue* data = root.FindDict("data")) {
    if (const std::string* s = data->FindString("serverTime"); s && !s->empty()) {
      synced_at = *s;
    }
  }

  runtime_by_profile_[ProfileIdFor(resolved)].syncing = false;
  WriteStoredCounts(resolved, counts);
  WriteStringPref(resolved, kSyncLastSyncedAtPref, synced_at);
  WriteStringPref(resolved, kSyncLastErrorPref, "");
  NotifyObservers(resolved);
}

void BrowseokaySyncService::ClearCloudData(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile);
  if (!resolved || !AccountSignedIn(resolved)) {
    return;
  }
  const uint64_t gen = CurrentGeneration(resolved);
  BrowseokayAccountService::GetInstance()->GetBearerToken(
      resolved, base::BindOnce(&BrowseokaySyncService::DoClearWithToken,
                               weak_factory_.GetWeakPtr(),
                               resolved->GetWeakPtr(), gen));
}

void BrowseokaySyncService::DoClearWithToken(base::WeakPtr<Profile> profile,
                                             uint64_t generation,
                                             std::string token) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile.get());
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  if (token.empty()) {
    FinishWithError(resolved, "请先登录 Browseokay 账号");
    return;
  }
  auto factory = UrlLoaderFactoryFor(resolved);
  if (!factory) {
    FinishWithError(resolved, "网络服务暂不可用");
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kSyncApiUrl);
  request->method = "DELETE";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kSyncTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(15));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokaySyncService::OnClearResponse,
                     weak_factory_.GetWeakPtr(), resolved->GetWeakPtr(),
                     generation, std::move(loader)),
      64 * 1024);
}

void BrowseokaySyncService::OnClearResponse(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* resolved = ResolveTargetProfile(profile.get());
  if (!resolved || IsStaleGeneration(resolved, generation)) {
    return;
  }
  int http_status = 0;
  ExtractHttpStatus(loader.get(), &http_status);
  if (!body || http_status != net::HTTP_OK) {
    FinishWithError(resolved, "清除云端数据失败");
    return;
  }
  WriteStringPref(resolved, kSyncLastSyncedAtPref, "");
  WriteStringPref(resolved, kSyncLastErrorPref, "");
  WriteStringPref(resolved, kSyncCountsJsonPref, "{}");
  NotifyObservers(resolved);
}

void BrowseokaySyncService::FinishWithError(Profile* profile,
                                            const std::string& error) {
  Profile* resolved = ResolveTargetProfile(profile);
  if (!resolved) {
    return;
  }
  runtime_by_profile_[ProfileIdFor(resolved)].syncing = false;
  WriteStringPref(resolved, kSyncLastErrorPref, error);
  NotifyObservers(resolved);
}

}  // namespace browseokay
