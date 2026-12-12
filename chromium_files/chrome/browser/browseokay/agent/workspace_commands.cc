// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/agent/workspace_commands.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/sync/browseokay_sync_service.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/common/pref_names.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/common/bookmark_metrics.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/prefs/pref_service.h"
#include "url/gurl.h"

namespace browseokay::workspace {
namespace {

constexpr char kDefaultWallpaperUrl[] =
    "https://models.okayok.ai/wallpapers/v1/full/studio-rays-mint.webp";
constexpr char kDefaultWallpaperLocalUrl[] =
    "chrome://browseokay-asset/default-wallpaper.webp";
constexpr size_t kMaxSitesCount = 5000;

base::Value ErrorResult(const std::string& message,
                        const std::string& error_code) {
  base::DictValue dict;
  dict.Set("error", message);
  dict.Set("error_code", error_code);
  return base::Value(std::move(dict));
}

std::optional<std::string> ExtractProfileIdArg(const base::ListValue& params,
                                               size_t index) {
  if (index >= params.size()) {
    return std::nullopt;
  }
  if (params[index].is_dict()) {
    if (const std::string* pid = params[index].GetDict().FindString("profileId")) {
      if (!pid->empty()) {
        return *pid;
      }
    }
  } else if (params[index].is_string() && !params[index].GetString().empty()) {
    return params[index].GetString();
  }
  return std::nullopt;
}

Profile* ResolveLoadedProfile(const std::optional<std::string>& profile_id,
                              std::string* error_out) {
  if (!g_browser_process || !g_browser_process->profile_manager()) {
    if (error_out) {
      *error_out = "Browser unavailable";
    }
    return nullptr;
  }
  ProfileManager* pm = g_browser_process->profile_manager();
  if (profile_id.has_value() && !profile_id->empty()) {
    for (Profile* p : pm->GetLoadedProfiles()) {
      if (p && p->GetPath().BaseName().AsUTF8Unsafe() == *profile_id) {
        return p->GetOriginalProfile();
      }
    }
    if (error_out) {
      *error_out = "Loaded profile not found: " + *profile_id;
    }
    return nullptr;
  }
  if (Profile* last = pm->GetLastUsedProfileIfLoaded()) {
    Profile* orig = last->GetOriginalProfile();
    if (orig && !orig->IsGuestSession()) {
      return orig;
    }
  }
  for (Profile* p : pm->GetLoadedProfiles()) {
    if (p && !p->IsOffTheRecord() && !p->IsGuestSession()) {
      return p->GetOriginalProfile();
    }
  }
  if (error_out) {
    *error_out = "No loaded profile available";
  }
  return nullptr;
}

std::string ProfileIdFor(Profile* profile) {
  return profile ? profile->GetPath().BaseName().AsUTF8Unsafe() : std::string();
}

base::DictValue BuildNtpStateDict(PrefService* prefs) {
  base::DictValue state;
  base::Value wallpaper_val;
  base::Value config_val;
  base::Value sites_val;
  int dim = 18;
  int blur = 0;
  bool minimal_mode = false;
  bool show_clock = true;
  bool daily_wallpaper = false;
  std::string daily_last_date;

  if (prefs) {
    if (prefs->HasPrefPath(kNtpWallpaperJsonPref)) {
      const std::string& wp_json = prefs->GetString(kNtpWallpaperJsonPref);
      if (!wp_json.empty()) {
        if (auto parsed =
                base::JSONReader::ReadDict(wp_json, base::JSON_PARSE_RFC)) {
          wallpaper_val = base::Value(std::move(*parsed));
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
      default_wp.Set("local_url", kDefaultWallpaperLocalUrl);
      wallpaper_val = base::Value(std::move(default_wp));
    }

    const std::string& cfg_json = prefs->GetString(kNtpConfigJsonPref);
    if (!cfg_json.empty()) {
      if (auto parsed =
              base::JSONReader::ReadDict(cfg_json, base::JSON_PARSE_RFC)) {
        config_val = base::Value(std::move(*parsed));
      }
    }
    const std::string& sites_json = prefs->GetString(kNtpSitesJsonPref);
    if (!sites_json.empty()) {
      if (auto parsed =
              base::JSONReader::ReadList(sites_json, base::JSON_PARSE_RFC)) {
        sites_val = base::Value(std::move(*parsed));
      }
    }
    dim = prefs->HasPrefPath(kNtpDimPref)
              ? std::clamp(prefs->GetInteger(kNtpDimPref), 0, 70)
              : (prefs->HasPrefPath(kNtpWallpaperJsonPref) ? 18 : 0);
    blur = std::clamp(prefs->GetInteger(kNtpBlurPref), 0, 20);
    minimal_mode = prefs->GetBoolean(kNtpMinimalModePref);
    show_clock = prefs->GetBoolean(kNtpShowClockPref);
    daily_wallpaper = prefs->GetBoolean(kNtpDailyWallpaperPref);
    daily_last_date = prefs->GetString(kNtpDailyLastDatePref);
  }

  state.Set("wallpaper", std::move(wallpaper_val));
  state.Set("config", std::move(config_val));
  state.Set("sites", std::move(sites_val));
  state.Set("dim", dim);
  state.Set("blur", blur);
  state.Set("minimalMode", minimal_mode);
  state.Set("showClock", show_clock);
  state.Set("dailyWallpaper", daily_wallpaper);
  state.Set("dailyLastDate", daily_last_date);
  return state;
}

bool ValidateSiteLeafDict(const base::DictValue& dict, std::string* err_out) {
  const std::string* url = dict.FindString("url");
  if (!url || url->empty()) {
    if (err_out) {
      *err_out = "Each site entry must have a non-empty string 'url'";
    }
    return false;
  }
  return true;
}

bool ValidateSitesList(const base::ListValue& sites, std::string* err_out) {
  if (sites.size() > kMaxSitesCount) {
    if (err_out) {
      *err_out = "Too many top-level sites (max 5000)";
    }
    return false;
  }
  for (const base::Value& item : sites) {
    if (!item.is_dict()) {
      if (err_out) {
        *err_out = "Each entry in 'sites' must be an object";
      }
      return false;
    }
    const base::DictValue& dict = item.GetDict();
    const std::string* type = dict.FindString("type");
    if (type && *type == "folder") {
      const base::ListValue* children = dict.FindList("children");
      if (!children) {
        if (err_out) {
          *err_out = "Folder entries must contain a 'children' array";
        }
        return false;
      }
      if (children->size() > kMaxSitesCount) {
        if (err_out) {
          *err_out = "Too many sites inside a folder (max 5000)";
        }
        return false;
      }
      for (const base::Value& child : *children) {
        if (!child.is_dict() ||
            !ValidateSiteLeafDict(child.GetDict(), err_out)) {
          return false;
        }
      }
    } else if (!ValidateSiteLeafDict(dict, err_out)) {
      return false;
    }
  }
  return true;
}

base::DictValue SerializeBookmarkNode(const bookmarks::BookmarkNode* node,
                                      bool include_children) {
  base::DictValue out;
  out.Set("id", base::NumberToString(node->id()));
  out.Set("title", base::UTF16ToUTF8(node->GetTitle()));
  out.Set("type", node->is_folder() ? "folder" : "url");
  if (node->parent()) {
    out.Set("parentId", base::NumberToString(node->parent()->id()));
    std::optional<size_t> idx = node->parent()->GetIndexOf(node);
    if (idx.has_value()) {
      out.Set("index", static_cast<int>(*idx));
    }
  }
  if (node->is_url()) {
    out.Set("url", node->url().spec());
  }
  if (include_children && node->is_folder()) {
    base::ListValue children;
    for (const auto& child : node->children()) {
      children.Append(SerializeBookmarkNode(child.get(), /*include_children=*/true));
    }
    out.Set("children", std::move(children));
  }
  return out;
}

void CollectMatchingBookmarks(const bookmarks::BookmarkNode* node,
                              const std::string& lower_query,
                              base::ListValue* out) {
  if (!node) {
    return;
  }
  if (!node->is_root()) {
    const std::string title_lower =
        base::ToLowerASCII(base::UTF16ToUTF8(node->GetTitle()));
    const std::string url_lower =
        node->is_url() ? base::ToLowerASCII(node->url().spec()) : std::string();
    if (title_lower.find(lower_query) != std::string::npos ||
        url_lower.find(lower_query) != std::string::npos) {
      out->Append(SerializeBookmarkNode(node, /*include_children=*/false));
    }
  }
  for (const auto& child : node->children()) {
    CollectMatchingBookmarks(child.get(), lower_query, out);
  }
}

bool IsAllowedBookmarkUrl(const GURL& url) {
  return url.is_valid() && (url.SchemeIsHTTPOrHTTPS() || url.SchemeIs("chrome"));
}

const bookmarks::BookmarkNode* FindBookmarkNodeByIdString(
    bookmarks::BookmarkModel* model,
    const std::string& id_str) {
  int64_t id = 0;
  if (!base::StringToInt64(id_str, &id)) {
    return nullptr;
  }
  return bookmarks::GetBookmarkNodeByID(model, id);
}

std::string ColorSchemeToString(ThemeService::BrowserColorScheme scheme) {
  switch (scheme) {
    case ThemeService::BrowserColorScheme::kLight:
      return "light";
    case ThemeService::BrowserColorScheme::kDark:
      return "dark";
    case ThemeService::BrowserColorScheme::kSystem:
      return "system";
  }
  return "system";
}

std::optional<ThemeService::BrowserColorScheme> ParseColorScheme(
    std::string_view value) {
  if (value == "system") {
    return ThemeService::BrowserColorScheme::kSystem;
  }
  if (value == "light") {
    return ThemeService::BrowserColorScheme::kLight;
  }
  if (value == "dark") {
    return ThemeService::BrowserColorScheme::kDark;
  }
  return std::nullopt;
}

struct AllowlistedPrefInfo {
  const char* key;
  const char* type;
  const char* description;
};

constexpr AllowlistedPrefInfo kAllowlistedPrefs[] = {
    {"appearance.color_scheme", "enum(system|light|dark)",
     "Browser color scheme (system, light, dark)"},
    {"browser.show_bookmark_bar", "boolean",
     "Show bookmarks bar below omnibox"},
    {"browser.show_home_button", "boolean", "Show home button in toolbar"},
    {"session.restore_on_startup", "enum_int(1|4|5)",
     "Startup behavior: 1=last session, 4=specific URLs, 5=New Tab Page"},
    {"browseokay.ambient_effects.enabled", "boolean",
     "Enable Browseokay ambient visual effects"},
    {"browseokay.agent_sprite.enabled", "boolean",
     "Show Browseokay agent sprite helper"},
    {"browseokay.agent_cursor_float.enabled", "boolean",
     "Show floating agent cursor"},
    {"browseokay.task_ring_spin.enabled", "boolean",
     "Animate agent task ring indicator"},
    {"browseokay.glass_frame.enabled", "boolean",
     "Enable translucent glass window frame"},
};

const AllowlistedPrefInfo* FindAllowlistedPref(std::string_view key) {
  for (const auto& info : kAllowlistedPrefs) {
    if (key == info.key) {
      return &info;
    }
  }
  return nullptr;
}

std::optional<base::Value> ReadAllowlistedPrefValue(Profile* profile,
                                                    std::string_view key) {
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (key == "appearance.color_scheme") {
    ThemeService* theme =
        profile ? ThemeServiceFactory::GetForProfile(profile) : nullptr;
    if (!theme) {
      return std::nullopt;
    }
    return base::Value(ColorSchemeToString(theme->GetBrowserColorScheme()));
  }
  if (key == "browser.show_bookmark_bar") {
    return prefs ? std::optional<base::Value>(base::Value(
                       prefs->GetBoolean(bookmarks::prefs::kShowBookmarkBar)))
                 : std::nullopt;
  }
  if (key == "browser.show_home_button") {
    return prefs ? std::optional<base::Value>(
                       base::Value(prefs->GetBoolean(prefs::kShowHomeButton)))
                 : std::nullopt;
  }
  if (key == "session.restore_on_startup") {
    return prefs ? std::optional<base::Value>(
                       base::Value(prefs->GetInteger(prefs::kRestoreOnStartup)))
                 : std::nullopt;
  }
  if (key == "browseokay.ambient_effects.enabled") {
    return base::Value(AmbientEffectsEnabled());
  }
  if (key == "browseokay.agent_sprite.enabled") {
    return base::Value(AgentSpriteEnabled());
  }
  if (key == "browseokay.agent_cursor_float.enabled") {
    return base::Value(AgentCursorFloatEnabled());
  }
  if (key == "browseokay.task_ring_spin.enabled") {
    return base::Value(TaskRingSpinEnabled());
  }
  if (key == "browseokay.glass_frame.enabled") {
    return base::Value(GlassFrameEnabled());
  }
  return std::nullopt;
}

bool ValidateAllowlistedPrefValue(std::string_view key,
                                  const base::Value& value,
                                  std::string* err_out) {
  if (!FindAllowlistedPref(key)) {
    if (err_out) {
      *err_out = "Preference key is not in the agent allowlist: " +
                 std::string(key);
    }
    return false;
  }
  if (key == "appearance.color_scheme") {
    if (!value.is_string() || !ParseColorScheme(value.GetString()).has_value()) {
      if (err_out) {
        *err_out = "appearance.color_scheme expects 'system', 'light', or 'dark'";
      }
      return false;
    }
    return true;
  }
  if (key == "session.restore_on_startup") {
    if (!value.is_int() || (value.GetInt() != 1 && value.GetInt() != 4 &&
                            value.GetInt() != 5)) {
      if (err_out) {
        *err_out = "session.restore_on_startup expects integer 1, 4, or 5";
      }
      return false;
    }
    return true;
  }
  if (!value.is_bool()) {
    if (err_out) {
      *err_out = std::string(key) + " expects a boolean";
    }
    return false;
  }
  return true;
}

bool WriteAllowlistedPrefValue(Profile* profile,
                               std::string_view key,
                               const base::Value& value) {
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (key == "appearance.color_scheme") {
    ThemeService* theme =
        profile ? ThemeServiceFactory::GetForProfile(profile) : nullptr;
    auto parsed = ParseColorScheme(value.GetString());
    if (!theme || !parsed.has_value()) {
      return false;
    }
    theme->SetBrowserColorScheme(*parsed);
    return true;
  }
  if (key == "browser.show_bookmark_bar") {
    if (!prefs) {
      return false;
    }
    prefs->SetBoolean(bookmarks::prefs::kShowBookmarkBar, value.GetBool());
    return true;
  }
  if (key == "browser.show_home_button") {
    if (!prefs) {
      return false;
    }
    prefs->SetBoolean(prefs::kShowHomeButton, value.GetBool());
    return true;
  }
  if (key == "session.restore_on_startup") {
    if (!prefs) {
      return false;
    }
    prefs->SetInteger(prefs::kRestoreOnStartup, value.GetInt());
    return true;
  }
  if (key == "browseokay.ambient_effects.enabled") {
    SetAmbientEffectsEnabled(value.GetBool());
    return true;
  }
  if (key == "browseokay.agent_sprite.enabled") {
    SetAgentSpriteEnabled(value.GetBool());
    return true;
  }
  if (key == "browseokay.agent_cursor_float.enabled") {
    SetAgentCursorFloatEnabled(value.GetBool());
    return true;
  }
  if (key == "browseokay.task_ring_spin.enabled") {
    SetTaskRingSpinEnabled(value.GetBool());
    return true;
  }
  if (key == "browseokay.glass_frame.enabled") {
    SetGlassFrameEnabled(value.GetBool());
    return true;
  }
  return false;
}

}  // namespace

base::Value NtpGetState(const base::ListValue& params) {
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 0), &err);
  if (!profile || !profile->GetPrefs()) {
    return ErrorResult(err.empty() ? "Profile unavailable" : err,
                       ego_errors::kBrowserUnavailable);
  }
  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("state", BuildNtpStateDict(profile->GetPrefs()));
  return base::Value(std::move(res));
}

base::Value NtpSaveState(const base::ListValue& params) {
  if (params.empty() || !params[0].is_dict()) {
    return ErrorResult("ntpSaveState expects a state patch object",
                       ego_errors::kInvalidArgument);
  }
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  PrefService* prefs = profile ? profile->GetPrefs() : nullptr;
  if (!profile || !prefs) {
    return ErrorResult(err.empty() ? "Profile unavailable" : err,
                       ego_errors::kBrowserUnavailable);
  }

  const base::DictValue& payload = params[0].GetDict();
  if (const base::Value* sites = payload.Find("sites")) {
    if (!sites->is_none()) {
      if (!sites->is_list()) {
        return ErrorResult("'sites' must be an array or null",
                           ego_errors::kInvalidArgument);
      }
      if (!ValidateSitesList(sites->GetList(), &err)) {
        return ErrorResult(err, ego_errors::kInvalidArgument);
      }
    }
  }
  if (const base::Value* config = payload.Find("config")) {
    if (!config->is_none() && !config->is_dict()) {
      return ErrorResult("'config' must be an object or null",
                         ego_errors::kInvalidArgument);
    }
  }
  if (const base::Value* wp = payload.Find("wallpaper")) {
    if (!wp->is_none() && !wp->is_dict()) {
      return ErrorResult("'wallpaper' must be an object or null",
                         ego_errors::kInvalidArgument);
    }
  }

  bool mutated = false;
  if (const base::Value* wallpaper = payload.Find("wallpaper")) {
    if (wallpaper->is_dict()) {
      std::string serialized;
      if (base::JSONWriter::Write(wallpaper->GetDict(), &serialized)) {
        prefs->SetString(kNtpWallpaperJsonPref, serialized);
        mutated = true;
      }
    } else if (wallpaper->is_none()) {
      prefs->SetString(kNtpWallpaperJsonPref, "");
      mutated = true;
    }
  }
  if (const base::Value* sites = payload.Find("sites")) {
    if (sites->is_list()) {
      std::string serialized;
      if (base::JSONWriter::Write(*sites, &serialized)) {
        prefs->SetString(kNtpSitesJsonPref, serialized);
        mutated = true;
      }
    } else if (sites->is_none()) {
      prefs->ClearPref(kNtpSitesJsonPref);
      mutated = true;
    }
  }
  if (std::optional<int> dim = payload.FindInt("dim")) {
    prefs->SetInteger(kNtpDimPref, std::clamp(*dim, 0, 70));
    mutated = true;
  }
  if (std::optional<int> blur = payload.FindInt("blur")) {
    prefs->SetInteger(kNtpBlurPref, std::clamp(*blur, 0, 20));
    mutated = true;
  }
  if (std::optional<bool> minimal = payload.FindBool("minimalMode")) {
    prefs->SetBoolean(kNtpMinimalModePref, *minimal);
    mutated = true;
  }
  if (std::optional<bool> show_clock = payload.FindBool("showClock")) {
    prefs->SetBoolean(kNtpShowClockPref, *show_clock);
    mutated = true;
  }
  if (std::optional<bool> daily = payload.FindBool("dailyWallpaper")) {
    prefs->SetBoolean(kNtpDailyWallpaperPref, *daily);
    mutated = true;
  }
  if (const std::string* date = payload.FindString("dailyLastDate")) {
    prefs->SetString(kNtpDailyLastDatePref, *date);
    mutated = true;
  }

  const base::Value* config = payload.Find("config");
  if (config && config->is_none()) {
    prefs->ClearPref(kNtpConfigJsonPref);
  } else if ((config && config->is_dict()) || mutated) {
    base::DictValue merged;
    double existing_ver = 0.0;
    std::string existing_sync_at;
    double existing_synced_mod = 0.0;
    const std::string& prev_json = prefs->GetString(kNtpConfigJsonPref);
    if (!prev_json.empty()) {
      if (auto prev =
              base::JSONReader::ReadDict(prev_json, base::JSON_PARSE_RFC)) {
        existing_ver = prev->FindDouble("lastSyncVersion").value_or(0.0);
        if (const std::string* at = prev->FindString("lastSyncAt")) {
          existing_sync_at = *at;
        }
        existing_synced_mod =
            prev->FindDouble("lastSyncedLocalModifiedAt").value_or(0.0);
        merged = std::move(*prev);
      }
    }
    if (config && config->is_dict()) {
      for (const auto [k, v] : config->GetDict()) {
        merged.Set(k, v.Clone());
      }
    }
    if (existing_ver > 0.0) {
      const double next_ver =
          merged.FindDouble("lastSyncVersion").value_or(0.0);
      merged.Set("lastSyncVersion", std::max(existing_ver, next_ver));
      if (!existing_sync_at.empty() && !merged.FindString("lastSyncAt")) {
        merged.Set("lastSyncAt", existing_sync_at);
      }
      if (existing_synced_mod > 0.0 &&
          !merged.FindDouble("lastSyncedLocalModifiedAt")) {
        merged.Set("lastSyncedLocalModifiedAt", existing_synced_mod);
      }
    }
    merged.Set("localModifiedAt",
               static_cast<double>(
                   base::Time::Now().InMillisecondsSinceUnixEpoch()));
    std::string serialized;
    if (base::JSONWriter::Write(merged, &serialized)) {
      prefs->SetString(kNtpConfigJsonPref, serialized);
    }
  }

  BrowseokaySyncService::GetInstance()->ScheduleNtpPush(profile);

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("state", BuildNtpStateDict(prefs));
  return base::Value(std::move(res));
}

base::Value BookmarksList(const base::ListValue& params) {
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 0), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  if (!model || !model->loaded()) {
    return ErrorResult("Bookmark model is not loaded yet",
                       ego_errors::kOperationFailed);
  }

  const base::DictValue* opts =
      !params.empty() && params[0].is_dict() ? &params[0].GetDict() : nullptr;
  const std::string* query = opts ? opts->FindString("query") : nullptr;
  const std::string* parent_id = opts ? opts->FindString("parentId") : nullptr;

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));

  if (query && !query->empty()) {
    base::ListValue items;
    CollectMatchingBookmarks(model->root_node(), base::ToLowerASCII(*query),
                             &items);
    res.Set("items", std::move(items));
    return base::Value(std::move(res));
  }
  if (parent_id && !parent_id->empty()) {
    const bookmarks::BookmarkNode* node =
        FindBookmarkNodeByIdString(model, *parent_id);
    if (!node || !node->is_folder()) {
      return ErrorResult("Bookmark folder not found: " + *parent_id,
                         ego_errors::kInvalidArgument);
    }
    res.Set("node", SerializeBookmarkNode(node, /*include_children=*/true));
    return base::Value(std::move(res));
  }

  base::DictValue roots;
  roots.Set("bookmarkBar",
            SerializeBookmarkNode(model->bookmark_bar_node(), true));
  roots.Set("other", SerializeBookmarkNode(model->other_node(), true));
  if (model->mobile_node()) {
    roots.Set("mobile", SerializeBookmarkNode(model->mobile_node(), true));
  }
  res.Set("roots", std::move(roots));
  return base::Value(std::move(res));
}

base::Value BookmarksAdd(const base::ListValue& params) {
  if (params.empty() || !params[0].is_dict()) {
    return ErrorResult("bookmarksAdd expects { title, url?, parentId?, index? }",
                       ego_errors::kInvalidArgument);
  }
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  if (!model || !model->loaded()) {
    return ErrorResult("Bookmark model is not loaded yet",
                       ego_errors::kOperationFailed);
  }

  const base::DictValue& opts = params[0].GetDict();
  const std::string* title = opts.FindString("title");
  const std::string* url_str = opts.FindString("url");
  const std::string* parent_id = opts.FindString("parentId");
  std::optional<int> index_opt = opts.FindInt("index");

  if (!title || title->empty()) {
    return ErrorResult("'title' is required", ego_errors::kInvalidArgument);
  }
  const bookmarks::BookmarkNode* parent = model->bookmark_bar_node();
  if (parent_id && !parent_id->empty()) {
    parent = FindBookmarkNodeByIdString(model, *parent_id);
    if (!parent || !parent->is_folder()) {
      return ErrorResult("Bookmark parent folder not found: " + *parent_id,
                         ego_errors::kInvalidArgument);
    }
  }
  const size_t max_idx = parent->children().size();
  const size_t index = index_opt.has_value()
                           ? std::min(max_idx, static_cast<size_t>(std::max(0, *index_opt)))
                           : max_idx;

  const bookmarks::BookmarkNode* created = nullptr;
  if (url_str && !url_str->empty()) {
    GURL gurl(*url_str);
    if (!IsAllowedBookmarkUrl(gurl)) {
      return ErrorResult("Invalid or unsupported bookmark URL (only http/https/chrome allowed)",
                         ego_errors::kInvalidArgument);
    }
    created = model->AddURL(parent, index, base::UTF8ToUTF16(*title), gurl,
                            /*meta_info=*/nullptr, std::nullopt, std::nullopt,
                            /*added_by_user=*/true);
  } else {
    created = model->AddFolder(parent, index, base::UTF8ToUTF16(*title));
  }
  if (!created) {
    return ErrorResult("Failed to create bookmark", ego_errors::kOperationFailed);
  }

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("node", SerializeBookmarkNode(created, /*include_children=*/false));
  return base::Value(std::move(res));
}

base::Value BookmarksUpdate(const base::ListValue& params) {
  if (params.empty() || !params[0].is_dict()) {
    return ErrorResult("bookmarksUpdate expects { id, title?, url? }",
                       ego_errors::kInvalidArgument);
  }
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  if (!model || !model->loaded()) {
    return ErrorResult("Bookmark model is not loaded yet",
                       ego_errors::kOperationFailed);
  }

  const base::DictValue& opts = params[0].GetDict();
  const std::string* id_str = opts.FindString("id");
  if (!id_str || id_str->empty()) {
    return ErrorResult("'id' is required", ego_errors::kInvalidArgument);
  }
  const bookmarks::BookmarkNode* node =
      FindBookmarkNodeByIdString(model, *id_str);
  if (!node || model->is_permanent_node(node)) {
    return ErrorResult("Editable bookmark not found: " + *id_str,
                       ego_errors::kInvalidArgument);
  }

  const std::string* title = opts.FindString("title");
  const std::string* url_str = opts.FindString("url");
  if (!title && !url_str) {
    return ErrorResult("At least one of 'title' or 'url' is required",
                       ego_errors::kInvalidArgument);
  }
  if (url_str) {
    if (node->is_folder()) {
      return ErrorResult("Cannot set URL on a bookmark folder",
                         ego_errors::kInvalidArgument);
    }
    GURL gurl(*url_str);
    if (!IsAllowedBookmarkUrl(gurl)) {
      return ErrorResult("Invalid or unsupported bookmark URL",
                         ego_errors::kInvalidArgument);
    }
    model->SetURL(node, gurl, bookmarks::metrics::BookmarkEditSource::kExtension);
  }
  if (title) {
    model->SetTitle(node, base::UTF8ToUTF16(*title),
                    bookmarks::metrics::BookmarkEditSource::kExtension);
  }

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("node", SerializeBookmarkNode(node, /*include_children=*/false));
  return base::Value(std::move(res));
}

base::Value BookmarksMove(const base::ListValue& params) {
  if (params.empty() || !params[0].is_dict()) {
    return ErrorResult("bookmarksMove expects { id, parentId?, index? }",
                       ego_errors::kInvalidArgument);
  }
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  if (!model || !model->loaded()) {
    return ErrorResult("Bookmark model is not loaded yet",
                       ego_errors::kOperationFailed);
  }

  const base::DictValue& opts = params[0].GetDict();
  const std::string* id_str = opts.FindString("id");
  if (!id_str || id_str->empty()) {
    return ErrorResult("'id' is required", ego_errors::kInvalidArgument);
  }
  const bookmarks::BookmarkNode* node =
      FindBookmarkNodeByIdString(model, *id_str);
  if (!node || model->is_permanent_node(node)) {
    return ErrorResult("Movable bookmark not found: " + *id_str,
                       ego_errors::kInvalidArgument);
  }

  const bookmarks::BookmarkNode* new_parent = node->parent();
  if (const std::string* parent_id = opts.FindString("parentId")) {
    if (!parent_id->empty()) {
      new_parent = FindBookmarkNodeByIdString(model, *parent_id);
      if (!new_parent || !new_parent->is_folder() || new_parent->is_root()) {
        return ErrorResult("Target parent folder not found: " + *parent_id,
                           ego_errors::kInvalidArgument);
      }
    }
  }
  if (!new_parent || bookmarks::IsDescendantOf(new_parent, node)) {
    return ErrorResult("Cannot move a bookmark folder inside itself",
                       ego_errors::kInvalidArgument);
  }
  const size_t max_idx = new_parent->children().size();
  const size_t index = opts.FindInt("index").has_value()
                           ? std::min(max_idx, static_cast<size_t>(std::max(0, *opts.FindInt("index"))))
                           : max_idx;
  model->Move(node, new_parent, index);

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("node", SerializeBookmarkNode(node, /*include_children=*/false));
  return base::Value(std::move(res));
}

base::Value BookmarksRemove(const base::ListValue& params) {
  if (params.empty() || !params[0].is_dict()) {
    return ErrorResult("bookmarksRemove expects { id, recursive? }",
                       ego_errors::kInvalidArgument);
  }
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  if (!model || !model->loaded()) {
    return ErrorResult("Bookmark model is not loaded yet",
                       ego_errors::kOperationFailed);
  }

  const base::DictValue& opts = params[0].GetDict();
  const std::string* id_str = opts.FindString("id");
  if (!id_str || id_str->empty()) {
    return ErrorResult("'id' is required", ego_errors::kInvalidArgument);
  }
  const bookmarks::BookmarkNode* node =
      FindBookmarkNodeByIdString(model, *id_str);
  if (!node || model->is_permanent_node(node)) {
    return ErrorResult("Removable bookmark not found: " + *id_str,
                       ego_errors::kInvalidArgument);
  }
  const bool recursive = opts.FindBool("recursive").value_or(false);
  if (node->is_folder() && !node->children().empty() && !recursive) {
    return ErrorResult(
        "Folder is not empty; pass recursive: true to remove it",
        ego_errors::kInvalidArgument);
  }
  model->Remove(node, bookmarks::metrics::BookmarkEditSource::kExtension,
                FROM_HERE);

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("removedId", *id_str);
  return base::Value(std::move(res));
}

base::Value PrefsList(const base::ListValue& params) {
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 0), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }

  base::ListValue items;
  for (const auto& info : kAllowlistedPrefs) {
    base::DictValue item;
    item.Set("key", info.key);
    item.Set("type", info.type);
    item.Set("risk", "green");
    item.Set("description", info.description);
    if (std::optional<base::Value> val =
            ReadAllowlistedPrefValue(profile, info.key)) {
      item.Set("value", std::move(*val));
    }
    items.Append(std::move(item));
  }

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("prefs", std::move(items));
  return base::Value(std::move(res));
}

base::Value PrefsGet(const base::ListValue& params) {
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }

  std::vector<std::string> keys;
  if (params.empty() || params[0].is_none()) {
    for (const auto& info : kAllowlistedPrefs) {
      keys.emplace_back(info.key);
    }
  } else if (params[0].is_string()) {
    const std::string& key = params[0].GetString();
    if (!FindAllowlistedPref(key)) {
      return ErrorResult("Preference key is not in the agent allowlist: " + key,
                         ego_errors::kInvalidArgument);
    }
    keys.push_back(key);
  } else if (params[0].is_list()) {
    for (const base::Value& entry : params[0].GetList()) {
      if (!entry.is_string() || !FindAllowlistedPref(entry.GetString())) {
        return ErrorResult("Invalid or disallowed preference key in list",
                           ego_errors::kInvalidArgument);
      }
      keys.push_back(entry.GetString());
    }
  } else {
    return ErrorResult("prefsGet expects string key, key array, or null",
                       ego_errors::kInvalidArgument);
  }

  base::DictValue values;
  for (const std::string& key : keys) {
    if (std::optional<base::Value> val = ReadAllowlistedPrefValue(profile, key)) {
      values.Set(key, std::move(*val));
    }
  }

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("values", std::move(values));
  return base::Value(std::move(res));
}

base::Value PrefsSet(const base::ListValue& params) {
  if (params.empty() || !params[0].is_dict()) {
    return ErrorResult("prefsSet expects an object of { key: value } pairs",
                       ego_errors::kInvalidArgument);
  }
  std::string err;
  Profile* profile =
      ResolveLoadedProfile(ExtractProfileIdArg(params, 1), &err);
  if (!profile) {
    return ErrorResult(err, ego_errors::kBrowserUnavailable);
  }

  const base::DictValue& updates = params[0].GetDict();
  if (updates.empty()) {
    return ErrorResult("prefsSet requires at least one preference key",
                       ego_errors::kInvalidArgument);
  }
  for (const auto [key, value] : updates) {
    if (!ValidateAllowlistedPrefValue(key, value, &err)) {
      return ErrorResult(err, ego_errors::kInvalidArgument);
    }
  }

  base::DictValue values;
  for (const auto [key, value] : updates) {
    if (!WriteAllowlistedPrefValue(profile, key, value)) {
      return ErrorResult("Failed to write preference: " + key,
                         ego_errors::kOperationFailed);
    }
    if (std::optional<base::Value> actual = ReadAllowlistedPrefValue(profile, key)) {
      values.Set(key, std::move(*actual));
    }
  }

  base::DictValue res;
  res.Set("ok", true);
  res.Set("profileId", ProfileIdFor(profile));
  res.Set("values", std::move(values));
  return base::Value(std::move(res));
}

}  // namespace browseokay::workspace
