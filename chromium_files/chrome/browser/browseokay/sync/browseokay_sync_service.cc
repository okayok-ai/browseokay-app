// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/sync/browseokay_sync_service.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/totp/browseokay_totp_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/sync/sync_service_factory.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/sync/base/passphrase_enums.h"
#include "components/sync/base/user_selectable_type.h"
#include "components/sync/model/type_entities_count.h"
#include "components/sync/service/sync_service.h"
#include "components/sync/service/sync_service_utils.h"
#include "components/sync/service/sync_user_settings.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "google_apis/gaia/google_service_auth_error.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/cpp/simple_url_loader_stream_consumer.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

constexpr char kSyncResetUrl[] = "https://api.browseokay.okayok.ai/v2/data";
constexpr char kSyncEventsUrl[] = "https://api.browseokay.okayok.ai/v2/events";
constexpr char kNtpCloudStateUrl[] =
    "https://api.browseokay.okayok.ai/v1/ntp/state";
constexpr char kDefaultWallpaperUrl[] =
    "https://models.okayok.ai/wallpapers/v1/full/studio-rays-mint.webp";
constexpr char kDefaultWallpaperLocalUrl[] =
    "chrome://browseokay-asset/default-wallpaper.webp";
constexpr size_t kMaxNtpCloudResponseBytes = 1024 * 1024;
constexpr base::TimeDelta kNtpPushDebounce = base::Milliseconds(1000);
constexpr base::TimeDelta kInitialSseBackoff = base::Seconds(2);
constexpr base::TimeDelta kMaxSseBackoff = base::Seconds(60);
constexpr base::TimeDelta kSseRefreshDebounce = base::Milliseconds(300);

constexpr net::NetworkTrafficAnnotationTag kNtpBackgroundSyncTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_ntp_background_sync", R"(
      semantics {
        sender: "Browseokay NTP Background Sync"
        description:
          "Synchronizes Browseokay New Tab Page layout and shortcut updates "
          "(from NTP, Side Panel, or CLI) with the signed-in user's cloud "
          "account."
        trigger: "Signed-in user modifies New Tab Page settings or sites."
        data: "New Tab Page config/sites JSON and Bearer token."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting: "Controlled via Browseokay NTP Cloud Sync setting."
      })");

bool BuildNtpSyncPayload(PrefService* prefs,
                         base::DictValue* out_payload,
                         int* out_base_version,
                         double* out_local_modified_at) {
  if (!prefs) {
    return false;
  }
  if (!prefs->HasPrefPath(kNtpSitesJsonPref) &&
      !prefs->HasPrefPath(kNtpConfigJsonPref) &&
      !prefs->HasPrefPath(kNtpWallpaperJsonPref)) {
    return false;
  }

  base::DictValue cfg;
  const std::string& cfg_json = prefs->GetString(kNtpConfigJsonPref);
  if (!cfg_json.empty()) {
    if (auto parsed = base::JSONReader::ReadDict(cfg_json, base::JSON_PARSE_RFC)) {
      cfg = std::move(*parsed);
    }
  }
  const bool cloud_sync_enabled =
      cfg.FindBool("cloudSyncEnabled").value_or(true);
  if (!cloud_sync_enabled) {
    return false;
  }

  const int base_version = static_cast<int>(
      cfg.FindDouble("lastSyncVersion").value_or(0.0));
  const double local_modified_at =
      cfg.FindDouble("localModifiedAt").value_or(0.0);
  const double last_synced_local_modified_at =
      cfg.FindDouble("lastSyncedLocalModifiedAt").value_or(0.0);
  if (base_version > 0 && local_modified_at <= last_synced_local_modified_at) {
    return false;
  }

  base::DictValue sync_cfg = cfg.Clone();
  sync_cfg.Remove("lastSyncVersion");
  sync_cfg.Remove("lastSyncAt");
  sync_cfg.Remove("localModifiedAt");
  sync_cfg.Remove("lastSyncedLocalModifiedAt");
  sync_cfg.Remove("wallpaperLastRotatedAt");

  base::Value wallpaper_val;
  if (prefs->HasPrefPath(kNtpWallpaperJsonPref)) {
    const std::string& wp_json = prefs->GetString(kNtpWallpaperJsonPref);
    if (!wp_json.empty()) {
      if (auto parsed =
              base::JSONReader::ReadDict(wp_json, base::JSON_PARSE_RFC)) {
        const std::string* wp_type = parsed->FindString("type");
        const std::string* wp_url = parsed->FindString("url");
        const bool is_local_blob =
            wp_type && *wp_type == "local" && wp_url &&
            (wp_url->size() > 220000 || wp_url->starts_with("data:") ||
             wp_url->starts_with("chrome://browseokay-asset/"));
        if (!is_local_blob) {
          parsed->Remove("local_url");
          wallpaper_val = base::Value(std::move(*parsed));
        }
      }
    }
  } else {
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
    wallpaper_val = base::Value(std::move(default_wp));
  }

  base::ListValue sites_list;
  const std::string& sites_json = prefs->GetString(kNtpSitesJsonPref);
  if (!sites_json.empty()) {
    if (auto parsed =
            base::JSONReader::ReadList(sites_json, base::JSON_PARSE_RFC)) {
      const size_t limit = std::min<size_t>(parsed->size(), 120);
      for (size_t i = 0; i < limit; ++i) {
        sites_list.Append((*parsed)[i].Clone());
      }
    }
  }

  const int dim = prefs->HasPrefPath(kNtpDimPref)
                      ? std::clamp(prefs->GetInteger(kNtpDimPref), 0, 70)
                      : (prefs->HasPrefPath(kNtpWallpaperJsonPref) ? 18 : 0);
  const int blur = std::clamp(prefs->GetInteger(kNtpBlurPref), 0, 20);

  out_payload->Set("wallpaper", std::move(wallpaper_val));
  out_payload->Set("dim", dim);
  out_payload->Set("blur", blur);
  out_payload->Set("minimalMode", prefs->GetBoolean(kNtpMinimalModePref));
  out_payload->Set("showClock", prefs->GetBoolean(kNtpShowClockPref));
  out_payload->Set("dailyWallpaper", prefs->GetBoolean(kNtpDailyWallpaperPref));
  out_payload->Set("dailyLastDate", "");
  out_payload->Set("config", std::move(sync_cfg));
  out_payload->Set("sites", std::move(sites_list));
  *out_base_version = base_version;
  *out_local_modified_at = local_modified_at;
  return true;
}

constexpr net::NetworkTrafficAnnotationTag kSyncEventsTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_cloud_sync_events", R"(
      semantics {
        sender: "Browseokay Cloud Sync SSE"
        description:
          "Maintains a long-lived Server-Sent Events stream with "
          "api.browseokay.okayok.ai so cross-device Chromium Sync changes trigger "
          "immediate pulls instead of waiting for periodic polling."
        trigger:
          "User is signed in with a Browseokay account."
        data:
          "Bearer session token in Authorization header."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting:
          "Controlled explicitly in chrome://settings/account."
      })");

std::optional<syncer::DataType> ProtoFieldToDataType(int field_id) {
  switch (field_id) {
    case 32904:
      return syncer::BOOKMARKS;
    case 963985:
      return syncer::HISTORY;
    case 150251:
      return syncer::HISTORY_DELETE_DIRECTIVES;
    case 50119:
      return syncer::SESSIONS;
    case 1004874:
      return syncer::SAVED_TAB_GROUP;
    case 411028:
      return syncer::READING_LIST;
    case 37702:
      return syncer::PREFERENCES;
    case 163425:
      return syncer::PRIORITY_PREFERENCES;
    case 41210:
      return syncer::THEMES;
    case 48119:
      return syncer::EXTENSIONS;
    case 96159:
      return syncer::EXTENSION_SETTINGS;
    case 45873:
      return syncer::PASSWORDS;
    case 31729:
      return syncer::AUTOFILL;
    case 63951:
      return syncer::AUTOFILL_PROFILE;
    case 1034378:
      return syncer::CONTACT_INFO;
    case 154522:
      return syncer::DEVICE_INFO;
    case 47745:
      return syncer::NIGORI;
    default:
      return std::nullopt;
  }
}

constexpr net::NetworkTrafficAnnotationTag kSyncResetTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_cloud_sync", R"(
      semantics {
        sender: "Browseokay Cloud Sync"
        description:
          "Clears encrypted server-side Chromium Sync data for the "
          "signed-in Browseokay user upon explicit request."
        trigger:
          "User clicks Clear cloud data in chrome://settings/account."
        data:
          "Bearer session token in Authorization header."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting:
          "Controlled explicitly in chrome://settings/account."
      })");

std::string FormatIsoUtc(base::Time t) {
  if (t.is_null()) {
    return std::string();
  }
  base::Time::Exploded e;
  t.UTCExplode(&e);
  return base::StringPrintf("%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", e.year,
                            e.month, e.day_of_month, e.hour, e.minute, e.second,
                            e.millisecond);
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

std::string TransportStateToString(syncer::SyncService::TransportState state) {
  switch (state) {
    case syncer::SyncService::TransportState::DISABLED:
      return "disabled";
    case syncer::SyncService::TransportState::PAUSED:
      return "paused";
    case syncer::SyncService::TransportState::START_DEFERRED:
    case syncer::SyncService::TransportState::INITIALIZING:
      return "initializing";
    case syncer::SyncService::TransportState::PENDING_DESIRED_CONFIGURATION:
    case syncer::SyncService::TransportState::CONFIGURING:
      return "configuring";
    case syncer::SyncService::TransportState::ACTIVE:
      return "active";
  }
  return "disabled";
}

std::string PassphraseTypeToString(
    std::optional<syncer::PassphraseType> passphrase_type) {
  if (!passphrase_type.has_value()) {
    return "unknown";
  }
  switch (*passphrase_type) {
    case syncer::PassphraseType::kKeystorePassphrase:
    case syncer::PassphraseType::kTrustedVaultPassphrase:
      return "keystore";
    case syncer::PassphraseType::kCustomPassphrase:
    case syncer::PassphraseType::kFrozenImplicitPassphrase:
      return "custom";
    case syncer::PassphraseType::kImplicitPassphrase:
      return "unknown";
  }
  return "unknown";
}

int SumMapKeys(const std::map<syncer::DataType, int>& counts,
               std::initializer_list<syncer::DataType> types) {
  int total = 0;
  for (syncer::DataType t : types) {
    auto it = counts.find(t);
    if (it != counts.end()) {
      total += it->second;
    }
  }
  return total;
}

void UpdateAggregateCounts(const std::map<syncer::DataType, int>& per_type,
                           SyncCounts* out) {
  out->bookmarks = SumMapKeys(per_type, {syncer::BOOKMARKS});
  out->history = SumMapKeys(per_type, {syncer::HISTORY});
  out->tabs = SumMapKeys(per_type, {syncer::SESSIONS, syncer::SAVED_TAB_GROUP});
  out->reading_list = SumMapKeys(per_type, {syncer::READING_LIST});
  out->settings = SumMapKeys(
      per_type,
      {syncer::PREFERENCES, syncer::PRIORITY_PREFERENCES, syncer::THEMES});
  out->extensions =
      SumMapKeys(per_type, {syncer::EXTENSIONS, syncer::EXTENSION_SETTINGS});
  out->passwords = SumMapKeys(per_type, {syncer::PASSWORDS});
  out->autofill = SumMapKeys(
      per_type, {syncer::AUTOFILL, syncer::AUTOFILL_PROFILE,
                 syncer::CONTACT_INFO});
}

void EnsureInitialSetupComplete(Profile* profile, syncer::SyncService* sync) {
  if (!profile || !sync) {
    return;
  }
  if (!BrowseokayAccountService::GetInstance()->IsSignedIn(profile)) {
    return;
  }
  syncer::SyncUserSettings* settings = sync->GetUserSettings();
  if (settings && sync->HasSyncConsent() &&
      !settings->IsInitialSyncFeatureSetupComplete()) {
    settings->SetInitialSyncFeatureSetupComplete();
  }
}

}  // namespace

base::DictValue SyncCounts::ToDict() const {
  base::DictValue dict;
  dict.Set("bookmarks", bookmarks);
  dict.Set("history", history);
  dict.Set("tabs", tabs);
  dict.Set("readingList", reading_list);
  dict.Set("settings", settings);
  dict.Set("extensions", extensions);
  dict.Set("passwords", passwords);
  dict.Set("autofill", autofill);
  return dict;
}

base::DictValue SyncState::ToDict() const {
  base::DictValue dict;
  dict.Set("syncing", syncing);
  dict.Set("transportState", transport_state);
  dict.Set("profileId", profile_id);
  dict.Set("lastSyncedAt", last_synced_at);
  dict.Set("lastError", last_error);
  dict.Set("bookmarksEnabled", bookmarks_enabled);
  dict.Set("historyEnabled", history_enabled);
  dict.Set("readingListEnabled", reading_list_enabled);
  dict.Set("settingsEnabled", settings_enabled);
  dict.Set("extensionsEnabled", extensions_enabled);
  dict.Set("passwordsEnabled", passwords_enabled);
  dict.Set("autofillEnabled", autofill_enabled);
  dict.Set("usingCustomPassphrase", using_custom_passphrase);
  dict.Set("encryptEverything", encrypt_everything);
  dict.Set("passphraseRequired", passphrase_required);
  dict.Set("passphraseType", passphrase_type);
  dict.Set("counts", counts.ToDict());
  return dict;
}

// static
BrowseokaySyncService* BrowseokaySyncService::GetInstance() {
  static base::NoDestructor<BrowseokaySyncService> instance;
  return instance.get();
}

class BrowseokaySyncService::SseStreamClient
    : public network::SimpleURLLoaderStreamConsumer {
 public:
  using ActivityCallback = base::RepeatingClosure;
  using EventCallback =
      base::RepeatingCallback<void(bool is_reset,
                                   syncer::DataTypeSet types,
                                   int64_t vault_version,
                                   bool vault_reset)>;
  using DisconnectCallback = base::OnceClosure;

  SseStreamClient(
      scoped_refptr<network::SharedURLLoaderFactory> factory,
      const std::string& token,
      ActivityCallback on_activity,
      EventCallback on_event,
      DisconnectCallback on_disconnect)
      : on_activity_(std::move(on_activity)),
        on_event_(std::move(on_event)),
        on_disconnect_(std::move(on_disconnect)) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = GURL(kSyncEventsUrl);
    request->method = "GET";
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    request->headers.SetHeader("Authorization", "Bearer " + token);
    request->headers.SetHeader("Accept", "text/event-stream");
    request->headers.SetHeader("Cache-Control", "no-cache");

    loader_ = network::SimpleURLLoader::Create(std::move(request),
                                               kSyncEventsTrafficAnnotation);
    loader_->DownloadAsStream(factory.get(), this);
  }

  ~SseStreamClient() override = default;

  void OnDataReceived(std::string_view string_piece,
                      base::OnceClosure resume) override {
    auto weak_self = weak_factory_.GetWeakPtr();
    if (on_activity_) {
      on_activity_.Run();
    }
    if (!weak_self) {
      return;
    }

    buffer_.append(string_piece);
    size_t newline_pos = std::string::npos;
    while ((newline_pos = buffer_.find('\n')) != std::string::npos) {
      std::string line = buffer_.substr(0, newline_pos);
      buffer_.erase(0, newline_pos + 1);
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty() || line[0] == ':') {
        continue;
      }
      if (line.starts_with("data:")) {
        std::string_view payload(line);
        payload.remove_prefix(5);
        payload = base::TrimWhitespaceASCII(payload, base::TRIM_ALL);
        HandleJsonPayload(payload);
        if (!weak_self) {
          return;
        }
      }
    }

    if (weak_self) {
      std::move(resume).Run();
    }
  }

  void OnComplete(bool success) override {
    if (on_disconnect_) {
      std::move(on_disconnect_).Run();
    }
  }

  void OnRetry(base::OnceClosure start_retry) override {
    buffer_.clear();
    std::move(start_retry).Run();
  }

 private:
  void HandleJsonPayload(std::string_view payload) {
    if (payload.empty() || !on_event_) {
      return;
    }
    std::optional<base::DictValue> dict =
        base::JSONReader::ReadDict(payload, base::JSON_PARSE_RFC);
    if (!dict) {
      return;
    }

    const bool is_reset = dict->FindBool("reset").value_or(false);
    const bool vault_reset = dict->FindBool("vaultReset").value_or(false);
    const int64_t vault_version =
        static_cast<int64_t>(dict->FindDouble("vaultVersion").value_or(0));
    syncer::DataTypeSet types;
    const base::ListValue* list = dict->FindList("types");
    if (list) {
      for (const base::Value& v : *list) {
        if (v.is_int()) {
          if (auto dt = ProtoFieldToDataType(v.GetInt())) {
            types.Put(*dt);
          }
        }
      }
    }
    if (types.empty() && !is_reset && (vault_version > 0 || vault_reset)) {
      on_event_.Run(false, types, vault_version, vault_reset);
      return;
    }
    if (types.empty()) {
      types = syncer::DataTypeSet::All();
    }
    on_event_.Run(is_reset, types, vault_version, vault_reset);
  }

  std::unique_ptr<network::SimpleURLLoader> loader_;
  std::string buffer_;
  ActivityCallback on_activity_;
  EventCallback on_event_;
  DisconnectCallback on_disconnect_;
  base::WeakPtrFactory<SseStreamClient> weak_factory_{this};
};

struct BrowseokaySyncService::NtpSyncRuntime {
  PrefChangeRegistrar pref_registrar;
  base::OneShotTimer push_timer;
  bool push_in_flight = false;
  bool push_queued = false;
  bool is_applying_meta = false;
  std::string last_pushed_payload_json;
  std::unique_ptr<network::SimpleURLLoader> loader;
};

struct BrowseokaySyncService::SseRuntimeState {
  std::unique_ptr<SseStreamClient> client;
  bool fetching_token = false;
  base::TimeDelta backoff = kInitialSseBackoff;
  base::OneShotTimer reconnect_timer;
  base::OneShotTimer refresh_debounce_timer;
  syncer::DataTypeSet pending_types;
};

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

syncer::SyncService* BrowseokaySyncService::EnsureObserved(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return nullptr;
  }
  const std::string pid = ProfileIdFor(target);
  if (pid.empty()) {
    return nullptr;
  }

  syncer::SyncService* sync = SyncServiceFactory::GetForProfile(target);
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  rt.profile = target;
  if (sync && rt.observed_service != sync) {
    if (rt.observed_service && rt.observed_service->HasObserver(this)) {
      rt.observed_service->RemoveObserver(this);
    }
    rt.observed_service = sync;
    if (!sync->HasObserver(this)) {
      sync->AddObserver(this);
    }
  }
  EnsureInitialSetupComplete(target, sync);
  EnsureNtpObserved(target);
  return sync;
}

Profile* BrowseokaySyncService::FindProfileForSyncService(
    const syncer::SyncService* sync) const {
  for (const auto& [pid, rt] : runtime_by_profile_) {
    if (rt.observed_service == sync) {
      return rt.profile;
    }
  }
  return nullptr;
}

SyncState BrowseokaySyncService::GetState(Profile* profile) const {
  Profile* target = ResolveTargetProfile(profile);
  SyncState state;
  state.profile_id = ProfileIdFor(target);
  if (!target) {
    return state;
  }

  auto it = runtime_by_profile_.find(state.profile_id);
  if (it != runtime_by_profile_.end()) {
    state.counts = it->second.counts;
    if (!it->second.last_error_override.empty()) {
      state.last_error = it->second.last_error_override;
    }
    if (it->second.clearing_cloud_data) {
      state.syncing = true;
    }
  }

  syncer::SyncService* sync = SyncServiceFactory::GetForProfile(target);
  if (!sync) {
    return state;
  }

  const syncer::SyncService::TransportState tstate = sync->GetTransportState();
  state.transport_state = TransportStateToString(tstate);
  if (tstate == syncer::SyncService::TransportState::INITIALIZING ||
      tstate == syncer::SyncService::TransportState::CONFIGURING ||
      tstate ==
          syncer::SyncService::TransportState::PENDING_DESIRED_CONFIGURATION) {
    state.syncing = true;
  }

  state.last_synced_at = FormatIsoUtc(sync->GetLastSyncedTimeForDebugging());

  if (state.last_error.empty()) {
    const GoogleServiceAuthError auth_err = sync->GetAuthError();
    if (auth_err.state() != GoogleServiceAuthError::NONE) {
      state.last_error = auth_err.ToString();
    } else if (sync->HasUnrecoverableError()) {
      state.last_error = sync->GetUnrecoverableErrorMessageForDebugging();
      if (state.last_error.empty()) {
        state.last_error = "Sync encountered an unrecoverable error";
      }
    }
  }

  const syncer::SyncUserSettings* settings = sync->GetUserSettings();
  if (settings) {
    const syncer::UserSelectableTypeSet selected = settings->GetSelectedTypes();
    state.bookmarks_enabled =
        selected.Has(syncer::UserSelectableType::kBookmarks);
    state.history_enabled =
        selected.Has(syncer::UserSelectableType::kHistory) ||
        selected.Has(syncer::UserSelectableType::kTabs);
    state.reading_list_enabled =
        selected.Has(syncer::UserSelectableType::kReadingList);
    state.settings_enabled =
        selected.Has(syncer::UserSelectableType::kPreferences) ||
        selected.Has(syncer::UserSelectableType::kThemes);
    state.extensions_enabled =
        selected.Has(syncer::UserSelectableType::kExtensions);
    state.passwords_enabled =
        selected.Has(syncer::UserSelectableType::kPasswords);
    state.autofill_enabled =
        selected.Has(syncer::UserSelectableType::kAutofill);

    state.using_custom_passphrase = settings->IsUsingExplicitPassphrase();
    state.passphrase_type =
        PassphraseTypeToString(settings->GetPassphraseType());
    if (sync->IsEngineInitialized()) {
      state.encrypt_everything = settings->IsEncryptEverythingEnabled();
      state.passphrase_required =
          settings->IsPassphraseRequiredForPreferredDataTypes();
    }
  }

  return state;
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
  syncer::SyncService* sync = EnsureObserved(target);
  if (!sync || !sync->GetUserSettings()) {
    return;
  }
  syncer::SyncUserSettings* settings = sync->GetUserSettings();
  syncer::UserSelectableTypeSet selected = settings->GetSelectedTypes();
  syncer::UserSelectableTypeSet registered =
      settings->GetRegisteredSelectableTypes();

  auto toggle = [&](syncer::UserSelectableType t) {
    if (!registered.Has(t)) {
      return;
    }
    if (enabled) {
      selected.Put(t);
    } else {
      selected.Remove(t);
    }
  };

  if (type == "bookmarks") {
    toggle(syncer::UserSelectableType::kBookmarks);
  } else if (type == "history") {
    toggle(syncer::UserSelectableType::kHistory);
    toggle(syncer::UserSelectableType::kTabs);
    toggle(syncer::UserSelectableType::kSavedTabGroups);
  } else if (type == "readingList") {
    toggle(syncer::UserSelectableType::kReadingList);
  } else if (type == "settings") {
    toggle(syncer::UserSelectableType::kPreferences);
    toggle(syncer::UserSelectableType::kThemes);
  } else if (type == "extensions") {
    toggle(syncer::UserSelectableType::kExtensions);
  } else if (type == "passwords") {
    toggle(syncer::UserSelectableType::kPasswords);
  } else if (type == "autofill") {
    toggle(syncer::UserSelectableType::kAutofill);
  } else {
    return;
  }

  selected.RetainAll(registered);
  settings->SetSelectedTypes(/*sync_everything=*/false, selected);
  RefreshCounts(target, sync);
  NotifyObservers(target);
}

void BrowseokaySyncService::OnSignedIn(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  if (!pid.empty()) {
    ProfileSyncRuntime& rt = runtime_by_profile_[pid];
    ++rt.generation;
    rt.last_error_override.clear();
  }
  syncer::SyncService* sync = EnsureObserved(target);
  RefreshCounts(target, sync);
  EnsureSseConnected(target);
  EnsureNtpObserved(target);
  NotifyObservers(target);
}

void BrowseokaySyncService::OnSignedOut(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  if (!pid.empty()) {
    ProfileSyncRuntime& rt = runtime_by_profile_[pid];
    ++rt.generation;
    rt.clearing_cloud_data = false;
    rt.last_error_override.clear();
    rt.per_type_counts.clear();
    rt.counts = SyncCounts{};
    StopSse(pid);
    StopNtpSync(pid);
  }
  NotifyObservers(target);
}

void BrowseokaySyncService::EnsurePeriodicSync(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  syncer::SyncService* sync = EnsureObserved(target);
  if (sync) {
    RefreshCounts(target, sync);
  }
  EnsureSseConnected(target);
  EnsureNtpObserved(target);
}

void BrowseokaySyncService::ScheduleNtpPush(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target) {
    return;
  }
  EnsureNtpObserved(target);
  const std::string pid = ProfileIdFor(target);
  if (!pid.empty()) {
    OnNtpPrefChanged(pid);
  }
}

void BrowseokaySyncService::SyncNow(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    return;
  }
  syncer::SyncService* sync = EnsureObserved(target);
  if (!sync) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  if (!pid.empty()) {
    runtime_by_profile_[pid].last_error_override.clear();
  }
  sync->TriggerRefresh(syncer::SyncService::TriggerRefreshSource::kUnknown,
                       syncer::DataTypeSet::All());
  RefreshCounts(target, sync);
  NotifyObservers(target);
}

bool BrowseokaySyncService::SetCustomPassphrase(Profile* profile,
                                                const std::string& passphrase,
                                                std::string* error_out) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    if (error_out) {
      *error_out = "请先登录 Browseokay 账号";
    }
    return false;
  }
  if (passphrase.empty()) {
    if (error_out) {
      *error_out = "同步口令不能为空";
    }
    return false;
  }
  syncer::SyncService* sync = EnsureObserved(target);
  if (!sync || !sync->IsEngineInitialized() || !sync->GetUserSettings()) {
    if (error_out) {
      *error_out = "同步引擎仍在初始化，请稍后再试";
    }
    return false;
  }
  syncer::SyncUserSettings* settings = sync->GetUserSettings();
  if (settings->IsUsingExplicitPassphrase()) {
    if (error_out) {
      *error_out = "已启用自定义同步口令；如需更改请先清除云端数据";
    }
    return false;
  }
  if (settings->IsPassphraseRequired()) {
    if (error_out) {
      *error_out = "请先输入当前同步口令解锁云端数据";
    }
    return false;
  }

  settings->SetEncryptionPassphrase(passphrase);
  NotifyObservers(target);
  return true;
}

bool BrowseokaySyncService::EnterDecryptionPassphrase(
    Profile* profile,
    const std::string& passphrase,
    std::string* error_out) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    if (error_out) {
      *error_out = "请先登录 Browseokay 账号";
    }
    return false;
  }
  if (passphrase.empty()) {
    if (error_out) {
      *error_out = "请输入同步口令";
    }
    return false;
  }
  syncer::SyncService* sync = EnsureObserved(target);
  if (!sync || !sync->IsEngineInitialized() || !sync->GetUserSettings()) {
    if (error_out) {
      *error_out = "同步引擎尚未就绪，请稍后再试";
    }
    return false;
  }
  syncer::SyncUserSettings* settings = sync->GetUserSettings();
  if (!settings->IsPassphraseRequired()) {
    return true;
  }
  const bool accepted = settings->SetDecryptionPassphrase(passphrase);
  if (!accepted) {
    if (error_out) {
      *error_out = "同步口令不正确，请重试";
    }
    return false;
  }
  NotifyObservers(target);
  return true;
}

void BrowseokaySyncService::RefreshCounts(Profile* profile,
                                          syncer::SyncService* sync) {
  if (!profile || !sync || !sync->IsEngineInitialized()) {
    return;
  }
  const std::string pid = ProfileIdFor(profile);
  if (pid.empty()) {
    return;
  }
  const uint64_t gen = runtime_by_profile_[pid].generation;
  sync->GetEntityCountsForDebugging(base::BindRepeating(
      &BrowseokaySyncService::OnEntityCountReceived,
      weak_factory_.GetWeakPtr(), profile->GetWeakPtr(), gen));
}

void BrowseokaySyncService::OnEntityCountReceived(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    const syncer::TypeEntitiesCount& count) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (pid.empty()) {
    return;
  }
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  if (rt.generation != generation) {
    return;
  }
  rt.per_type_counts[count.type] = count.non_tombstone_entities;
  UpdateAggregateCounts(rt.per_type_counts, &rt.counts);
  NotifyObservers(target);
}

void BrowseokaySyncService::OnStateChanged(syncer::SyncService* sync) {
  Profile* target = FindProfileForSyncService(sync);
  if (!target) {
    return;
  }
  EnsureInitialSetupComplete(target, sync);
  if (sync &&
      sync->GetTransportState() == syncer::SyncService::TransportState::ACTIVE) {
    EnsureSseConnected(target);
  }
  NotifyObservers(target);
}

void BrowseokaySyncService::OnSyncCycleCompleted(syncer::SyncService* sync) {
  Profile* target = FindProfileForSyncService(sync);
  if (!target) {
    return;
  }
  RefreshCounts(target, sync);
  NotifyObservers(target);
}

void BrowseokaySyncService::OnSyncShutdown(syncer::SyncService* sync) {
  for (auto& [pid, rt] : runtime_by_profile_) {
    if (rt.observed_service == sync) {
      if (sync->HasObserver(this)) {
        sync->RemoveObserver(this);
      }
      rt.observed_service = nullptr;
      StopSse(pid);
    }
  }
}

void BrowseokaySyncService::StopSse(const std::string& profile_id) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || !it->second.sse) {
    return;
  }
  it->second.sse->reconnect_timer.Stop();
  it->second.sse->refresh_debounce_timer.Stop();
  it->second.sse->client.reset();
  it->second.sse.reset();
}

void BrowseokaySyncService::EnsureSseConnected(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  if (pid.empty()) {
    return;
  }
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  rt.profile = target;
  if (!rt.sse) {
    rt.sse = std::make_unique<SseRuntimeState>();
  }
  if (rt.sse->client || rt.sse->fetching_token ||
      rt.sse->reconnect_timer.IsRunning()) {
    return;
  }
  rt.sse->fetching_token = true;
  const uint64_t gen = rt.generation;

  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target, base::BindOnce(&BrowseokaySyncService::StartSseWithToken,
                             weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                             gen));
}

void BrowseokaySyncService::StartSseWithToken(base::WeakPtr<Profile> profile,
                                              uint64_t generation,
                                              std::string token) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (pid.empty()) {
    return;
  }
  auto it = runtime_by_profile_.find(pid);
  if (it == runtime_by_profile_.end() || it->second.generation != generation ||
      !it->second.sse) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  rt.sse->fetching_token = false;

  if (!BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    StopSse(pid);
    return;
  }
  if (token.empty()) {
    ScheduleSseReconnect(pid, generation);
    return;
  }

  auto* partition = target->GetDefaultStoragePartition();
  auto factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  if (!factory) {
    ScheduleSseReconnect(pid, generation);
    return;
  }

  rt.sse->client = std::make_unique<SseStreamClient>(
      factory, token,
      base::BindRepeating(&BrowseokaySyncService::OnSseActivity,
                          weak_factory_.GetWeakPtr(), pid, generation),
      base::BindRepeating(&BrowseokaySyncService::OnSseEvent,
                          weak_factory_.GetWeakPtr(), pid, generation),
      base::BindOnce(&BrowseokaySyncService::OnSseDisconnected,
                     weak_factory_.GetWeakPtr(), pid, generation));
}

void BrowseokaySyncService::OnSseActivity(const std::string& profile_id,
                                          uint64_t generation) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || it->second.generation != generation ||
      !it->second.sse) {
    return;
  }
  it->second.sse->backoff = kInitialSseBackoff;
}

void BrowseokaySyncService::OnSseEvent(const std::string& profile_id,
                                       uint64_t generation,
                                       bool is_reset,
                                       syncer::DataTypeSet types,
                                       int64_t vault_version,
                                       bool vault_reset) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || it->second.generation != generation ||
      !it->second.sse) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  Profile* target = rt.profile;
  if (!target) {
    return;
  }

  if (vault_version > 0 || vault_reset) {
    totp::BrowseokayTotpService::GetInstance()->OnRemoteVaultEvent(
        target, vault_version, vault_reset);
    if (!is_reset && types.empty()) {
      return;
    }
  }

  if (is_reset) {
    rt.last_error_override.clear();
    rt.per_type_counts.clear();
    rt.counts = SyncCounts{};
    rt.sse->pending_types.Clear();
    rt.sse->refresh_debounce_timer.Stop();
    if (syncer::SyncService* sync = SyncServiceFactory::GetForProfile(target)) {
      sync->ResetSyncDataForCustomAuth();
    }
    NotifyObservers(target);
    return;
  }

  rt.sse->pending_types.PutAll(types);
  rt.sse->refresh_debounce_timer.Start(
      FROM_HERE, kSseRefreshDebounce,
      base::BindOnce(&BrowseokaySyncService::FlushPendingSseRefresh,
                     weak_factory_.GetWeakPtr(), profile_id, generation));
}

void BrowseokaySyncService::FlushPendingSseRefresh(
    const std::string& profile_id,
    uint64_t generation) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || it->second.generation != generation ||
      !it->second.sse) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  syncer::DataTypeSet types = rt.sse->pending_types;
  rt.sse->pending_types.Clear();
  if (types.empty()) {
    return;
  }

  Profile* target = rt.profile;
  if (!target || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    return;
  }
  if (syncer::SyncService* sync = SyncServiceFactory::GetForProfile(target)) {
    sync->TriggerRefresh(
        syncer::SyncService::TriggerRefreshSource::kSyncInvalidationsService,
        types);
  }
}

void BrowseokaySyncService::OnSseDisconnected(const std::string& profile_id,
                                              uint64_t generation) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || it->second.generation != generation ||
      !it->second.sse) {
    return;
  }
  it->second.sse->client.reset();
  ScheduleSseReconnect(profile_id, generation);
}

void BrowseokaySyncService::ScheduleSseReconnect(const std::string& profile_id,
                                                 uint64_t generation) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || it->second.generation != generation ||
      !it->second.sse) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  if (!rt.profile ||
      !BrowseokayAccountService::GetInstance()->IsSignedIn(rt.profile)) {
    return;
  }

  const base::TimeDelta delay = rt.sse->backoff;
  rt.sse->backoff = std::min(rt.sse->backoff * 2, kMaxSseBackoff);
  rt.sse->reconnect_timer.Start(
      FROM_HERE, delay,
      base::BindOnce(
          [](base::WeakPtr<BrowseokaySyncService> self,
             base::WeakPtr<Profile> profile, uint64_t gen) {
            if (!self || !profile) {
              return;
            }
            Profile* target = profile->GetOriginalProfile();
            const std::string pid = ProfileIdFor(target);
            if (!pid.empty()) {
              auto found = self->runtime_by_profile_.find(pid);
              if (found != self->runtime_by_profile_.end() &&
                  found->second.generation == gen) {
                self->EnsureSseConnected(target);
              }
            }
          },
          weak_factory_.GetWeakPtr(), rt.profile->GetWeakPtr(), generation));
}

void BrowseokaySyncService::ClearCloudData(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    return;
  }
  const std::string pid = ProfileIdFor(target);
  if (pid.empty()) {
    return;
  }
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  rt.profile = target;
  rt.clearing_cloud_data = true;
  rt.last_error_override.clear();
  const uint64_t gen = ++rt.generation;
  NotifyObservers(target);

  BrowseokayAccountService::GetInstance()->GetBearerToken(
      target, base::BindOnce(&BrowseokaySyncService::DoClearWithToken,
                             weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                             gen));
}

void BrowseokaySyncService::DoClearWithToken(base::WeakPtr<Profile> profile,
                                             uint64_t generation,
                                             std::string token) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (pid.empty() || runtime_by_profile_[pid].generation != generation) {
    return;
  }
  if (token.empty()) {
    runtime_by_profile_[pid].clearing_cloud_data = false;
    runtime_by_profile_[pid].last_error_override = "请重新登录后再清除云端数据";
    NotifyObservers(target);
    return;
  }
  auto factory = target->GetDefaultStoragePartition()
                     ? target->GetDefaultStoragePartition()
                           ->GetURLLoaderFactoryForBrowserProcess()
                     : nullptr;
  if (!factory) {
    runtime_by_profile_[pid].clearing_cloud_data = false;
    runtime_by_profile_[pid].last_error_override = "Network loader unavailable";
    NotifyObservers(target);
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kSyncResetUrl);
  request->method = "DELETE";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kSyncResetTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(20));
  auto* raw = loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokaySyncService::OnClearResponse,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     generation, std::move(loader)),
      64 * 1024);
}

void BrowseokaySyncService::OnClearResponse(
    base::WeakPtr<Profile> profile,
    uint64_t generation,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  if (pid.empty() || runtime_by_profile_[pid].generation != generation) {
    return;
  }
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  rt.clearing_cloud_data = false;

  const int code = loader->ResponseInfo() && loader->ResponseInfo()->headers
                       ? loader->ResponseInfo()->headers->response_code()
                       : 0;
  if (!body || code >= 400) {
    rt.last_error_override =
        base::StringPrintf("清除云端数据失败 (HTTP %d)", code);
    NotifyObservers(target);
    return;
  }

  rt.last_error_override.clear();
  rt.per_type_counts.clear();
  rt.counts = SyncCounts{};
  if (syncer::SyncService* sync = SyncServiceFactory::GetForProfile(target)) {
    sync->ResetSyncDataForCustomAuth();
  }
  NotifyObservers(target);
}

void BrowseokaySyncService::EnsureNtpObserved(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* target = ResolveTargetProfile(profile);
  if (!target || target->IsOffTheRecord()) {
    return;
  }
  PrefService* prefs = target->GetPrefs();
  const std::string pid = ProfileIdFor(target);
  if (!prefs || pid.empty()) {
    return;
  }
  ProfileSyncRuntime& rt = runtime_by_profile_[pid];
  rt.profile = target;
  if (!rt.ntp) {
    rt.ntp = std::make_unique<NtpSyncRuntime>();
  }
  if (rt.ntp->pref_registrar.prefs() == prefs) {
    return;
  }
  rt.ntp->pref_registrar.Reset();
  rt.ntp->pref_registrar.Init(prefs);
  auto callback = base::BindRepeating(&BrowseokaySyncService::OnNtpPrefChanged,
                                      weak_factory_.GetWeakPtr(), pid);
  rt.ntp->pref_registrar.Add(kNtpWallpaperJsonPref, callback);
  rt.ntp->pref_registrar.Add(kNtpDimPref, callback);
  rt.ntp->pref_registrar.Add(kNtpBlurPref, callback);
  rt.ntp->pref_registrar.Add(kNtpMinimalModePref, callback);
  rt.ntp->pref_registrar.Add(kNtpShowClockPref, callback);
  rt.ntp->pref_registrar.Add(kNtpDailyWallpaperPref, callback);
  rt.ntp->pref_registrar.Add(kNtpConfigJsonPref, callback);
  rt.ntp->pref_registrar.Add(kNtpSitesJsonPref, callback);
}

void BrowseokaySyncService::StopNtpSync(const std::string& profile_id) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || !it->second.ntp) {
    return;
  }
  it->second.ntp->push_timer.Stop();
  it->second.ntp->loader.reset();
  it->second.ntp->push_in_flight = false;
  it->second.ntp->push_queued = false;
  it->second.ntp->last_pushed_payload_json.clear();
}

void BrowseokaySyncService::OnNtpPrefChanged(const std::string& profile_id) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || !it->second.ntp) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  if (rt.ntp->is_applying_meta || !rt.profile ||
      !BrowseokayAccountService::GetInstance()->IsSignedIn(rt.profile)) {
    return;
  }
  base::DictValue unused_payload;
  int base_version = 0;
  double local_modified_at = 0.0;
  if (!BuildNtpSyncPayload(rt.profile->GetPrefs(), &unused_payload,
                           &base_version, &local_modified_at)) {
    return;
  }
  const uint64_t gen = rt.generation;
  rt.ntp->push_timer.Start(
      FROM_HERE, kNtpPushDebounce,
      base::BindOnce(&BrowseokaySyncService::ExecuteNtpPush,
                     weak_factory_.GetWeakPtr(), profile_id, gen));
}

void BrowseokaySyncService::ExecuteNtpPush(const std::string& profile_id,
                                           uint64_t generation) {
  auto it = runtime_by_profile_.find(profile_id);
  if (it == runtime_by_profile_.end() || !it->second.ntp) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  if (rt.generation != generation || !rt.profile ||
      !BrowseokayAccountService::GetInstance()->IsSignedIn(rt.profile)) {
    return;
  }
  if (rt.ntp->push_in_flight) {
    rt.ntp->push_queued = true;
    return;
  }
  base::DictValue payload;
  int base_version = 0;
  double local_modified_at = 0.0;
  if (!BuildNtpSyncPayload(rt.profile->GetPrefs(), &payload, &base_version,
                           &local_modified_at)) {
    return;
  }
  std::string payload_json;
  if (!base::JSONWriter::Write(payload, &payload_json) ||
      payload_json == rt.ntp->last_pushed_payload_json) {
    return;
  }
  rt.ntp->push_in_flight = true;
  BrowseokayAccountService::GetInstance()->GetBearerToken(
      rt.profile,
      base::BindOnce(&BrowseokaySyncService::OnNtpPushTokenReady,
                     weak_factory_.GetWeakPtr(), rt.profile->GetWeakPtr(),
                     generation, std::move(payload_json), base_version,
                     local_modified_at));
}

void BrowseokaySyncService::OnNtpPushTokenReady(base::WeakPtr<Profile> profile,
                                                uint64_t generation,
                                                std::string payload_json,
                                                int base_version,
                                                double local_modified_at,
                                                std::string token) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  auto it = runtime_by_profile_.find(pid);
  if (it == runtime_by_profile_.end() || !it->second.ntp ||
      it->second.generation != generation) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  if (token.empty() || !BrowseokayAccountService::GetInstance()->IsSignedIn(target)) {
    rt.ntp->push_in_flight = false;
    return;
  }
  content::StoragePartition* partition = target->GetDefaultStoragePartition();
  auto factory =
      partition ? partition->GetURLLoaderFactoryForBrowserProcess() : nullptr;
  auto parsed_payload =
      base::JSONReader::ReadDict(payload_json, base::JSON_PARSE_RFC);
  if (!factory || !parsed_payload.has_value()) {
    rt.ntp->push_in_flight = false;
    return;
  }
  base::DictValue body;
  body.Set("payload", std::move(*parsed_payload));
  body.Set("base_version", base_version);
  body.Set("force", false);
  body.Set("auto_backup_before_overwrite", false);
  std::string body_json;
  if (!base::JSONWriter::Write(body, &body_json)) {
    rt.ntp->push_in_flight = false;
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kNtpCloudStateUrl);
  request->method = "PUT";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);
  request->headers.SetHeader("Accept", "application/json");

  rt.ntp->loader = network::SimpleURLLoader::Create(
      std::move(request), kNtpBackgroundSyncTrafficAnnotation);
  rt.ntp->loader->AttachStringForUpload(body_json, "application/json");
  rt.ntp->loader->SetAllowHttpErrorResults(true);
  rt.ntp->loader->SetTimeoutDuration(base::Seconds(12));
  network::SimpleURLLoader* raw = rt.ntp->loader.get();
  raw->DownloadToString(
      factory.get(),
      base::BindOnce(&BrowseokaySyncService::OnNtpPushResponse,
                     weak_factory_.GetWeakPtr(), target->GetWeakPtr(),
                     generation, std::move(payload_json), local_modified_at),
      kMaxNtpCloudResponseBytes);
}

void BrowseokaySyncService::OnNtpPushResponse(base::WeakPtr<Profile> profile,
                                              uint64_t generation,
                                              std::string payload_json,
                                              double local_modified_at,
                                              std::optional<std::string> body) {
  if (!profile) {
    return;
  }
  Profile* target = profile->GetOriginalProfile();
  const std::string pid = ProfileIdFor(target);
  auto it = runtime_by_profile_.find(pid);
  if (it == runtime_by_profile_.end() || !it->second.ntp ||
      it->second.generation != generation) {
    return;
  }
  ProfileSyncRuntime& rt = it->second;
  std::unique_ptr<network::SimpleURLLoader> loader = std::move(rt.ntp->loader);
  rt.ntp->push_in_flight = false;

  const int status_code =
      loader && loader->ResponseInfo() && loader->ResponseInfo()->headers
          ? loader->ResponseInfo()->headers->response_code()
          : 0;
  if (status_code >= 200 && status_code < 300 && body.has_value()) {
    if (auto parsed = base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC)) {
      rt.ntp->last_pushed_payload_json = std::move(payload_json);
      if (PrefService* prefs = target->GetPrefs()) {
        base::DictValue cfg;
        const std::string& cfg_json = prefs->GetString(kNtpConfigJsonPref);
        if (!cfg_json.empty()) {
          if (auto existing =
                  base::JSONReader::ReadDict(cfg_json, base::JSON_PARSE_RFC)) {
            cfg = std::move(*existing);
          }
        }
        const double server_ver = parsed->FindDouble("version").value_or(0.0);
        const double cur_ver = cfg.FindDouble("lastSyncVersion").value_or(0.0);
        if (server_ver > 0.0) {
          cfg.Set("lastSyncVersion", std::max(cur_ver, server_ver));
        }
        if (const std::string* updated_at = parsed->FindString("updated_at")) {
          cfg.Set("lastSyncAt", *updated_at);
        }
        if (local_modified_at > 0.0) {
          cfg.Set("lastSyncedLocalModifiedAt", local_modified_at);
        }
        std::string serialized;
        if (base::JSONWriter::Write(cfg, &serialized)) {
          rt.ntp->is_applying_meta = true;
          prefs->SetString(kNtpConfigJsonPref, serialized);
          rt.ntp->is_applying_meta = false;
        }
      }
    }
  }

  if (rt.ntp->push_queued) {
    rt.ntp->push_queued = false;
    rt.ntp->push_timer.Start(
        FROM_HERE, kNtpPushDebounce,
        base::BindOnce(&BrowseokaySyncService::ExecuteNtpPush,
                       weak_factory_.GetWeakPtr(), pid, generation));
  }
}

}  // namespace browseokay
