// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/migration/browser_data_migrator.h"

#import <AppKit/AppKit.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#include <string.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/barrier_closure.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/common/chrome_paths.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_access_result.h"
#include "net/cookies/cookie_constants.h"
#include "net/cookies/cookie_inclusion_status.h"
#include "net/cookies/cookie_options.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "third_party/sqlite/sqlite3.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

struct BrowserSpec {
  const char* id;
  const char* name;
  const char* rel_user_data_dir;
  const char* keychain_service;
  const char* keychain_account;
};

constexpr BrowserSpec kChromiumSpecs[] = {
    {"chrome", "Google Chrome", "Google/Chrome", "Chrome Safe Storage",
     "Chrome"},
    {"chrome_canary", "Google Chrome Canary", "Google/Chrome Canary",
     "Chrome Safe Storage", "Chrome"},
    {"arc", "Arc", "Arc/User Data", "Arc Safe Storage", "Arc"},
    {"edge", "Microsoft Edge", "Microsoft Edge", "Microsoft Edge Safe Storage",
     "Microsoft Edge"},
    {"brave", "Brave", "BraveSoftware/Brave-Browser", "Brave Safe Storage",
     "Brave"},
    {"ego", "Ego Lite", "Citro Labs/ego lite", "ego safe storage", "ego"},
};

struct RawCookie {
  std::string host_key;
  std::string name;
  std::string value;
  std::string path;
  int64_t creation_utc = 0;
  int64_t expires_utc = 0;
  int64_t last_access_utc = 0;
  bool secure = false;
  bool http_only = false;
  int same_site = -1;
};

struct BookmarkNodeData {
  bool is_folder = false;
  std::string title;
  std::string url;
  std::vector<BookmarkNodeData> children;
};

struct ImportedBookmarksPayload {
  std::vector<BookmarkNodeData> bar_nodes;
  std::vector<BookmarkNodeData> other_nodes;
};

struct HistoryEntry {
  std::string url;
  std::string title;
  int64_t last_visit_time = 0;
};

struct PreparedImportPayload {
  bool keychain_denied = false;
  bool had_cookies_db = false;
  std::string error;
  std::vector<RawCookie> cookies;
  ImportedBookmarksPayload bookmarks;
  std::vector<HistoryEntry> history;
};

base::FilePath GetApplicationSupportDir() {
  NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
      NSApplicationSupportDirectory, NSUserDomainMask, YES);
  if (dirs.count == 0) {
    return {};
  }
  return base::FilePath(base::SysNSStringToUTF8(dirs[0]));
}

base::FilePath GetUserLibraryDir() {
  NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
      NSLibraryDirectory, NSUserDomainMask, YES);
  if (dirs.count == 0) {
    return {};
  }
  return base::FilePath(base::SysNSStringToUTF8(dirs[0]));
}

base::FilePath FindCookiesDbPath(const base::FilePath& profile_dir) {
  base::FilePath modern = profile_dir.Append("Network").Append("Cookies");
  if (base::PathExists(modern)) {
    return modern;
  }
  base::FilePath legacy = profile_dir.Append("Cookies");
  if (base::PathExists(legacy)) {
    return legacy;
  }
  return {};
}

void CopyDbWithSidecars(const base::FilePath& src_db,
                        const base::FilePath& dst_db) {
  base::CopyFile(src_db, dst_db);
  for (const char* suffix : {"-wal", "-shm", "-journal"}) {
    base::FilePath src_sidecar(src_db.value() + suffix);
    if (base::PathExists(src_sidecar)) {
      base::CopyFile(src_sidecar, base::FilePath(dst_db.value() + suffix));
    }
  }
}

std::vector<DiscoveredBrowser> DiscoverSourceBrowsersSync() {
  std::vector<DiscoveredBrowser> out;
  base::FilePath self_user_data;
  if (base::PathService::Get(chrome::DIR_USER_DATA, &self_user_data) &&
      !self_user_data.empty()) {
    const base::FilePath abs_self = base::MakeAbsoluteFilePath(self_user_data);
    if (!abs_self.empty()) {
      self_user_data = abs_self;
    }
  }
  const base::FilePath app_support = GetApplicationSupportDir();
  if (!app_support.empty()) {
    for (const auto& spec : kChromiumSpecs) {
      const base::FilePath root = app_support.Append(spec.rel_user_data_dir);
      if (!base::DirectoryExists(root)) {
        continue;
      }
      if (!self_user_data.empty()) {
        const base::FilePath abs_root = base::MakeAbsoluteFilePath(root);
        if (root == self_user_data ||
            (!abs_root.empty() && abs_root == self_user_data)) {
          continue;
        }
      }

      std::vector<std::pair<std::string, std::string>> profiles;
      const base::FilePath local_state_path = root.Append("Local State");
      std::string local_state_raw;
      if (base::PathExists(local_state_path) &&
          base::ReadFileToString(local_state_path, &local_state_raw)) {
        if (auto parsed =
                base::JSONReader::Read(local_state_raw, base::JSON_PARSE_RFC)) {
          if (const base::DictValue* dict = parsed->GetIfDict()) {
            if (const base::DictValue* profile_dict = dict->FindDict("profile")) {
              if (const base::DictValue* cache =
                      profile_dict->FindDict("info_cache")) {
                for (const auto [dir_name, val] : *cache) {
                  std::string display = dir_name;
                  if (const base::DictValue* entry = val.GetIfDict()) {
                    if (const std::string* n = entry->FindString("name")) {
                      if (!n->empty()) {
                        display = *n;
                      }
                    }
                  }
                  profiles.emplace_back(dir_name, display);
                }
              }
            }
          }
        }
      }
      if (profiles.empty()) {
        if (base::DirectoryExists(root.Append("Default"))) {
          profiles.emplace_back("Default", "Default");
        }
        base::FileEnumerator enumerator(
            root, false, base::FileEnumerator::DIRECTORIES, "Profile *");
        for (base::FilePath entry = enumerator.Next(); !entry.empty();
             entry = enumerator.Next()) {
          std::string name = entry.BaseName().AsUTF8Unsafe();
          profiles.emplace_back(name, name);
        }
      }

      std::sort(profiles.begin(), profiles.end(),
                [](const auto& a, const auto& b) {
                  if (a.first == "Default") {
                    return true;
                  }
                  if (b.first == "Default") {
                    return false;
                  }
                  return a.first < b.first;
                });

      for (const auto& [dir_name, display_name] : profiles) {
        const base::FilePath pdir = root.Append(dir_name);
        if (!base::DirectoryExists(pdir)) {
          continue;
        }
        const bool has_cookies = !FindCookiesDbPath(pdir).empty();
        const bool has_bookmarks = base::PathExists(pdir.Append("Bookmarks"));
        const bool has_history = base::PathExists(pdir.Append("History"));
        if (!has_cookies && !has_bookmarks && !has_history) {
          continue;
        }

        DiscoveredBrowser item;
        item.id = std::string(spec.id) + ":" + dir_name;
        item.browser_name = spec.name;
        item.profile_name = display_name;
        item.profile_dir = pdir.AsUTF8Unsafe();
        item.keychain_service = spec.keychain_service;
        item.keychain_account = spec.keychain_account;
        item.kind = "chromium";
        item.has_cookies = has_cookies;
        item.has_bookmarks = has_bookmarks;
        item.has_history = has_history;
        out.push_back(std::move(item));
      }
    }
  }

  // Safari Bookmarks.
  const base::FilePath lib_dir = GetUserLibraryDir();
  if (!lib_dir.empty()) {
    const base::FilePath safari_dir = lib_dir.Append("Safari");
    const base::FilePath safari_bookmarks =
        safari_dir.Append("Bookmarks.plist");
    if (base::PathExists(safari_bookmarks)) {
      DiscoveredBrowser item;
      item.id = "safari:Default";
      item.browser_name = "Safari";
      item.profile_name = "Default";
      item.profile_dir = safari_dir.AsUTF8Unsafe();
      item.kind = "safari";
      item.has_cookies = false;
      item.has_bookmarks = true;
      item.has_history = false;
      out.push_back(std::move(item));
    }
  }

  return out;
}

std::optional<std::string> LookupKeychainPassphrase(const std::string& service,
                                                    const std::string& account,
                                                    bool* denied,
                                                    OSStatus* out_status) {
  if (denied) {
    *denied = false;
  }
  if (out_status) {
    *out_status = errSecSuccess;
  }
  if (service.empty()) {
    return std::nullopt;
  }
  @autoreleasepool {
    NSMutableDictionary* query = [NSMutableDictionary dictionaryWithDictionary:@{
      (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
      (__bridge id)kSecAttrService : base::SysUTF8ToNSString(service),
      (__bridge id)kSecReturnData : @YES,
      (__bridge id)kSecMatchLimit : (__bridge id)kSecMatchLimitOne,
    }];
    if (!account.empty()) {
      query[(__bridge id)kSecAttrAccount] = base::SysUTF8ToNSString(account);
    }
    CFTypeRef result = nullptr;
    OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
    if (out_status) {
      *out_status = status;
    }
    if (status != errSecSuccess) {
      LOG(WARNING) << "browseokay migrate: SecItemCopyMatching(" << service
                   << ") failed with OSStatus=" << status;
      if (status == errSecAuthFailed || status == errSecUserCanceled ||
          status == errSecInteractionNotAllowed ||
          status == errSecNoAccessForItem) {
        if (denied) {
          *denied = true;
        }
      }
      if (result) {
        CFRelease(result);
      }
      return std::nullopt;
    }
    id obj = CFBridgingRelease(result);
    if (![obj isKindOfClass:[NSData class]]) {
      return std::nullopt;
    }
    NSData* data = (NSData*)obj;
    return std::string(static_cast<const char*>(data.bytes), data.length);
  }
}

bool DeriveChromiumMacAesKey(const std::string& passphrase,
                             uint8_t out_key[kCCKeySizeAES128]) {
  static constexpr char kSalt[] = "saltysalt";
  static constexpr uint32_t kIterations = 1003;
  CCCryptorStatus status = CCKeyDerivationPBKDF(
      kCCPBKDF2, passphrase.data(), passphrase.size(),
      reinterpret_cast<const uint8_t*>(kSalt), sizeof(kSalt) - 1,
      kCCPRFHmacAlgSHA1, kIterations, out_key, kCCKeySizeAES128);
  return status == kCCSuccess;
}

std::optional<std::string> DecryptChromiumMacCookie(
    const std::string& encrypted_value,
    const uint8_t key[kCCKeySizeAES128],
    const std::string& host_key,
    int db_version) {
  if (encrypted_value.size() < 3) {
    return std::nullopt;
  }
  const std::string prefix = encrypted_value.substr(0, 3);
  if (prefix != "v10" && prefix != "v11") {
    return std::nullopt;
  }
  const std::string_view cipher_view =
      std::string_view(encrypted_value).substr(3);
  if (cipher_view.empty()) {
    return std::string();
  }

  static constexpr char kIv[kCCBlockSizeAES128] = {
      ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
      ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
  };

  std::vector<uint8_t> buf(cipher_view.size() + kCCBlockSizeAES128);
  size_t out_len = 0;
  CCCryptorStatus status = CCCrypt(
      kCCDecrypt, kCCAlgorithmAES128, kCCOptionPKCS7Padding, key,
      kCCKeySizeAES128, kIv, cipher_view.data(), cipher_view.size(), buf.data(),
      buf.size(), &out_len);
  if (status != kCCSuccess) {
    return std::nullopt;
  }

  std::string plain(reinterpret_cast<const char*>(buf.data()), out_len);
  // Chromium >= M130 (meta version >= 24) prepends SHA256(host_key) (32 bytes).
  if (plain.size() >= CC_SHA256_DIGEST_LENGTH &&
      (db_version >= 24 || !host_key.empty())) {
    uint8_t digest[CC_SHA256_DIGEST_LENGTH] = {};
    CC_SHA256(host_key.data(), static_cast<CC_LONG>(host_key.size()), digest);
    const std::string_view expected(reinterpret_cast<const char*>(digest),
                                    CC_SHA256_DIGEST_LENGTH);
    if (std::string_view(plain).substr(0, CC_SHA256_DIGEST_LENGTH) ==
        expected) {
      plain.erase(0, CC_SHA256_DIGEST_LENGTH);
    } else if (db_version >= 24) {
      return std::nullopt;
    }
  }
  return plain;
}

std::string SqliteText(sqlite3_stmt* stmt, int col) {
  const unsigned char* text = sqlite3_column_text(stmt, col);
  int bytes = sqlite3_column_bytes(stmt, col);
  if (!text || bytes <= 0) {
    return {};
  }
  return std::string(reinterpret_cast<const char*>(text),
                     static_cast<size_t>(bytes));
}

std::string SqliteBlob(sqlite3_stmt* stmt, int col) {
  const void* blob = sqlite3_column_blob(stmt, col);
  int bytes = sqlite3_column_bytes(stmt, col);
  if (!blob || bytes <= 0) {
    return {};
  }
  return std::string(static_cast<const char*>(blob), static_cast<size_t>(bytes));
}

BookmarkNodeData ParseChromiumBookmarkDict(const base::DictValue& dict) {
  BookmarkNodeData node;
  if (const std::string* name = dict.FindString("name")) {
    node.title = *name;
  }
  const std::string* type = dict.FindString("type");
  if (type && *type == "folder") {
    node.is_folder = true;
    if (const base::ListValue* children = dict.FindList("children")) {
      for (const base::Value& child : *children) {
        if (const base::DictValue* cdict = child.GetIfDict()) {
          node.children.push_back(ParseChromiumBookmarkDict(*cdict));
        }
      }
    }
  } else if (const std::string* url = dict.FindString("url")) {
    node.is_folder = false;
    node.url = *url;
  }
  return node;
}

void ParseChromiumBookmarks(const base::FilePath& file,
                            ImportedBookmarksPayload* out) {
  std::string raw;
  if (!base::PathExists(file) || !base::ReadFileToString(file, &raw)) {
    return;
  }
  auto parsed = base::JSONReader::Read(raw, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    return;
  }
  const base::DictValue* roots = parsed->GetDict().FindDict("roots");
  if (!roots) {
    return;
  }
  if (const base::DictValue* bar = roots->FindDict("bookmark_bar")) {
    BookmarkNodeData root = ParseChromiumBookmarkDict(*bar);
    out->bar_nodes = std::move(root.children);
  }
  if (const base::DictValue* other = roots->FindDict("other")) {
    BookmarkNodeData root = ParseChromiumBookmarkDict(*other);
    out->other_nodes = std::move(root.children);
  }
  if (const base::DictValue* synced = roots->FindDict("synced")) {
    BookmarkNodeData root = ParseChromiumBookmarkDict(*synced);
    for (auto& c : root.children) {
      out->other_nodes.push_back(std::move(c));
    }
  }
}

void ParseSafariPlistDict(NSDictionary* dict,
                          std::vector<BookmarkNodeData>* target) {
  if (![dict isKindOfClass:[NSDictionary class]]) {
    return;
  }
  NSString* type = dict[@"WebBookmarkType"];
  if ([type isEqualToString:@"WebBookmarkTypeLeaf"]) {
    NSString* url = dict[@"URLString"];
    NSDictionary* uri_dict = dict[@"URIDictionary"];
    NSString* title =
        [uri_dict isKindOfClass:[NSDictionary class]] ? uri_dict[@"title"] : nil;
    if ([url isKindOfClass:[NSString class]] && url.length > 0) {
      BookmarkNodeData item;
      item.is_folder = false;
      item.url = base::SysNSStringToUTF8(url);
      item.title =
          [title isKindOfClass:[NSString class]] ? base::SysNSStringToUTF8(title)
                                                 : item.url;
      target->push_back(std::move(item));
    }
    return;
  }
  if ([type isEqualToString:@"WebBookmarkTypeList"]) {
    NSString* title = dict[@"Title"];
    NSArray* children = dict[@"Children"];
    if (![children isKindOfClass:[NSArray class]]) {
      return;
    }
    if ([title isKindOfClass:[NSString class]] &&
        ([title isEqualToString:@"BookmarksBar"] ||
         [title isEqualToString:@"Favorites"])) {
      for (id child in children) {
        ParseSafariPlistDict(child, target);
      }
      return;
    }
    BookmarkNodeData folder;
    folder.is_folder = true;
    folder.title = [title isKindOfClass:[NSString class]]
                         ? base::SysNSStringToUTF8(title)
                         : "Safari";
    for (id child in children) {
      ParseSafariPlistDict(child, &folder.children);
    }
    if (!folder.children.empty()) {
      target->push_back(std::move(folder));
    }
  }
}

void ParseSafariBookmarks(const base::FilePath& file,
                          ImportedBookmarksPayload* out) {
  @autoreleasepool {
    NSData* data = [NSData
        dataWithContentsOfFile:base::SysUTF8ToNSString(file.AsUTF8Unsafe())];
    if (!data) {
      return;
    }
    NSError* error = nil;
    id plist = [NSPropertyListSerialization propertyListWithData:data
                                                         options:NSPropertyListImmutable
                                                          format:nil
                                                           error:&error];
    if (![plist isKindOfClass:[NSDictionary class]]) {
      return;
    }
    NSArray* children = ((NSDictionary*)plist)[@"Children"];
    if (![children isKindOfClass:[NSArray class]]) {
      return;
    }
    for (id item in children) {
      if (![item isKindOfClass:[NSDictionary class]]) {
        continue;
      }
      NSString* title = ((NSDictionary*)item)[@"Title"];
      if ([title isKindOfClass:[NSString class]] &&
          ([title isEqualToString:@"BookmarksBar"] ||
           [title isEqualToString:@"Favorites"])) {
        ParseSafariPlistDict(item, &out->bar_nodes);
      } else if ([title isKindOfClass:[NSString class]] &&
                 ([title isEqualToString:@"BookmarksMenu"] ||
                  [title isEqualToString:@"com.apple.ReadingList"])) {
        ParseSafariPlistDict(item, &out->other_nodes);
      } else {
        ParseSafariPlistDict(item, &out->other_nodes);
      }
    }
  }
}

PreparedImportPayload PrepareImportOnWorker(ImportOptions options) {
  PreparedImportPayload payload;
  const base::FilePath profile_dir =
      base::FilePath::FromUTF8Unsafe(options.profile_dir);
  if (!base::DirectoryExists(profile_dir)) {
    payload.error = "Source profile directory does not exist";
    return payload;
  }

  base::ScopedTempDir temp_dir;
  if (!temp_dir.CreateUniqueTempDir()) {
    payload.error = "Failed to allocate temporary directory";
    return payload;
  }

  if (options.kind == "safari") {
    if (options.import_bookmarks) {
      ParseSafariBookmarks(profile_dir.Append("Bookmarks.plist"),
                           &payload.bookmarks);
      if (payload.bookmarks.bar_nodes.empty() &&
          payload.bookmarks.other_nodes.empty()) {
        payload.error =
            "无法读取 Safari 书签（macOS 隐私限制或文件为空），可在系统设置中授权或从其他浏览器导入。";
      }
    }
    return payload;
  }

  // Chromium Bookmarks.
  if (options.import_bookmarks) {
    ParseChromiumBookmarks(profile_dir.Append("Bookmarks"), &payload.bookmarks);
  }

  // Chromium Cookies.
  if (options.import_cookies) {
    base::FilePath cookies_src = FindCookiesDbPath(profile_dir);
    if (!cookies_src.empty()) {
      payload.had_cookies_db = true;
      OSStatus keychain_status = errSecSuccess;
      std::optional<std::string> passphrase;
      if (!options.test_passphrase.empty()) {
        passphrase = options.test_passphrase;
      } else {
        passphrase = LookupKeychainPassphrase(
            options.keychain_service, options.keychain_account,
            &payload.keychain_denied, &keychain_status);
      }

      uint8_t aes_key[kCCKeySizeAES128] = {};
      bool have_key = passphrase.has_value() &&
                      DeriveChromiumMacAesKey(*passphrase, aes_key);

      if (!payload.keychain_denied && !have_key &&
          keychain_status != errSecSuccess &&
          keychain_status != errSecItemNotFound && payload.error.empty()) {
        payload.error =
            "读取浏览器钥匙串密钥失败 (OSStatus=" +
            base::NumberToString(static_cast<int>(keychain_status)) + ")";
      }

      if (!payload.keychain_denied && have_key) {
        const base::FilePath cookies_dst =
            temp_dir.GetPath().Append("Cookies");
        CopyDbWithSidecars(cookies_src, cookies_dst);

        sqlite3* db = nullptr;
        if (sqlite3_open_v2(cookies_dst.AsUTF8Unsafe().c_str(), &db,
                            SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK) {
          int db_version = 0;
          sqlite3_stmt* meta_stmt = nullptr;
          if (sqlite3_prepare_v2(
                  db, "SELECT value FROM meta WHERE key = 'version'", -1,
                  &meta_stmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(meta_stmt) == SQLITE_ROW) {
              db_version = sqlite3_column_int(meta_stmt, 0);
            }
            sqlite3_finalize(meta_stmt);
          }

          int encrypted_rows = 0;
          int decrypt_failed_rows = 0;
          sqlite3_stmt* stmt = nullptr;
          const char* sql =
              "SELECT host_key, name, value, encrypted_value, path, "
              "creation_utc, expires_utc, last_access_utc, is_secure, "
              "is_httponly, samesite FROM cookies";
          if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
              RawCookie c;
              c.host_key = SqliteText(stmt, 0);
              c.name = SqliteText(stmt, 1);
              std::string plain_value = SqliteText(stmt, 2);
              std::string encrypted_value = SqliteBlob(stmt, 3);
              c.path = SqliteText(stmt, 4);
              c.creation_utc = sqlite3_column_int64(stmt, 5);
              c.expires_utc = sqlite3_column_int64(stmt, 6);
              c.last_access_utc = sqlite3_column_int64(stmt, 7);
              c.secure = sqlite3_column_int(stmt, 8) != 0;
              c.http_only = sqlite3_column_int(stmt, 9) != 0;
              c.same_site = sqlite3_column_int(stmt, 10);

              if (c.host_key.empty() || c.name.empty()) {
                continue;
              }
              if (!encrypted_value.empty()) {
                ++encrypted_rows;
                auto decrypted = DecryptChromiumMacCookie(
                    encrypted_value, aes_key, c.host_key, db_version);
                if (!decrypted.has_value()) {
                  ++decrypt_failed_rows;
                  continue;
                }
                c.value = std::move(*decrypted);
              } else {
                c.value = std::move(plain_value);
              }
              payload.cookies.push_back(std::move(c));
            }
            sqlite3_finalize(stmt);
          }
          sqlite3_close(db);
          if (encrypted_rows > 0 && payload.cookies.empty() &&
              decrypt_failed_rows > 0 && payload.error.empty()) {
            LOG(WARNING) << "browseokay migrate: cookie decryption failed for "
                         << decrypt_failed_rows << " of " << encrypted_rows
                         << " rows (db_version=" << db_version << ")";
            payload.error =
                "无法解密源浏览器 Cookie（钥匙串密钥不匹配或加密版本不受支持）";
          }
        }
      }
    }
  }

  // Chromium History.
  if (options.import_history) {
    base::FilePath history_src = profile_dir.Append("History");
    if (base::PathExists(history_src)) {
      const base::FilePath history_dst = temp_dir.GetPath().Append("History");
      CopyDbWithSidecars(history_src, history_dst);
      sqlite3* db = nullptr;
      if (sqlite3_open_v2(history_dst.AsUTF8Unsafe().c_str(), &db,
                          SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK) {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "SELECT url, title, last_visit_time FROM urls WHERE hidden = 0 "
            "ORDER BY last_visit_time DESC LIMIT 2000";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
          while (sqlite3_step(stmt) == SQLITE_ROW) {
            HistoryEntry entry;
            entry.url = SqliteText(stmt, 0);
            entry.title = SqliteText(stmt, 1);
            entry.last_visit_time = sqlite3_column_int64(stmt, 2);
            if (!entry.url.empty()) {
              payload.history.push_back(std::move(entry));
            }
          }
          sqlite3_finalize(stmt);
        }
        sqlite3_close(db);
      }
    }
  }

  return payload;
}

net::CookieSameSite ToCookieSameSite(int raw) {
  switch (raw) {
    case 0:
      return net::CookieSameSite::NO_RESTRICTION;
    case 1:
      return net::CookieSameSite::LAX_MODE;
    case 2:
      return net::CookieSameSite::STRICT_MODE;
    default:
      return net::CookieSameSite::UNSPECIFIED;
  }
}

void InsertBookmarkNodes(bookmarks::BookmarkModel* model,
                         const bookmarks::BookmarkNode* parent,
                         const std::vector<BookmarkNodeData>& nodes,
                         int* imported_count) {
  if (!model || !parent) {
    return;
  }
  std::set<std::string> existing_urls;
  for (const auto& child : parent->children()) {
    if (child->is_url()) {
      existing_urls.insert(child->url().spec());
    }
  }
  for (const auto& node : nodes) {
    if (node.is_folder) {
      const bookmarks::BookmarkNode* existing_folder = nullptr;
      const std::u16string title16 = base::UTF8ToUTF16(node.title);
      for (const auto& child : parent->children()) {
        if (child->is_folder() && child->GetTitle() == title16) {
          existing_folder = child.get();
          break;
        }
      }
      if (!existing_folder) {
        existing_folder =
            model->AddFolder(parent, parent->children().size(), title16);
      }
      InsertBookmarkNodes(model, existing_folder, node.children, imported_count);
    } else {
      GURL url(node.url);
      if (!url.is_valid()) {
        continue;
      }
      if (existing_urls.count(url.spec())) {
        continue;
      }
      existing_urls.insert(url.spec());
      model->AddURL(parent, parent->children().size(),
                    base::UTF8ToUTF16(node.title), url);
      ++(*imported_count);
    }
  }
}

void OnPreparedImportLoaded(Profile* profile,
                            ImportOptions options,
                            base::OnceCallback<void(ImportResult)> callback,
                            PreparedImportPayload payload) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto result = std::make_shared<ImportResult>();
  result->keychain_denied = payload.keychain_denied;
  result->error = payload.error;

  if (profile && (profile->IsSystemProfile() || profile->IsGuestSession())) {
    profile = g_browser_process && g_browser_process->profile_manager()
                  ? g_browser_process->profile_manager()->GetLastUsedProfile()
                  : nullptr;
  }

  if (!profile) {
    result->error = "Profile unavailable";
    std::move(callback).Run(*result);
    return;
  }

  // Import bookmarks synchronously on UI thread.
  if (options.import_bookmarks) {
    if (bookmarks::BookmarkModel* model =
            BookmarkModelFactory::GetForBrowserContext(profile);
        model && model->loaded()) {
      InsertBookmarkNodes(model, model->bookmark_bar_node(),
                          payload.bookmarks.bar_nodes,
                          &result->bookmarks_imported);
      InsertBookmarkNodes(model, model->other_node(),
                          payload.bookmarks.other_nodes,
                          &result->bookmarks_imported);
    }
  }

  // Import history synchronously on UI thread.
  if (options.import_history && !payload.history.empty()) {
    if (history::HistoryService* hs = HistoryServiceFactory::GetForProfile(
            profile, ServiceAccessType::EXPLICIT_ACCESS)) {
      for (const auto& item : payload.history) {
        GURL url(item.url);
        if (!url.is_valid() ||
            (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIs("file"))) {
          continue;
        }
        base::Time visit_time =
            item.last_visit_time > 0
                ? base::Time::FromDeltaSinceWindowsEpoch(
                      base::Microseconds(item.last_visit_time))
                : base::Time::Now();
        hs->AddPage(url, visit_time, history::SOURCE_OS_MIGRATION_IMPORTED);
        if (!item.title.empty()) {
          hs->SetPageTitle(url, base::UTF8ToUTF16(item.title));
        }
        ++result->history_imported;
      }
    }
  }

  // Import cookies asynchronously into NetworkContext CookieManager.
  network::mojom::CookieManager* cookie_manager = nullptr;
  if (options.import_cookies && !payload.cookies.empty()) {
    if (content::StoragePartition* sp = profile->GetDefaultStoragePartition()) {
      cookie_manager = sp->GetCookieManagerForBrowserProcess();
    }
  }

  if (!cookie_manager || payload.cookies.empty()) {
    result->ok = result->error.empty();
    std::move(callback).Run(*result);
    return;
  }

  struct PendingCookie {
    std::unique_ptr<net::CanonicalCookie> cookie;
    GURL source_url;
  };
  std::vector<PendingCookie> valid_cookies;
  valid_cookies.reserve(payload.cookies.size());

  for (const auto& raw : payload.cookies) {
    std::string clean_host = raw.host_key;
    const bool is_domain_cookie =
        !clean_host.empty() && clean_host.front() == '.';
    if (is_domain_cookie) {
      clean_host.erase(0, 1);
    }
    if (clean_host.empty()) {
      ++result->cookies_failed;
      continue;
    }
    const std::string path = raw.path.empty() ? "/" : raw.path;
    const std::string scheme = raw.secure ? "https://" : "http://";
    GURL source_url(scheme + clean_host + path);
    if (!source_url.is_valid()) {
      ++result->cookies_failed;
      continue;
    }

    const base::Time creation =
        raw.creation_utc > 0
            ? base::Time::FromDeltaSinceWindowsEpoch(
                  base::Microseconds(raw.creation_utc))
            : base::Time::Now();
    const base::Time expiration =
        raw.expires_utc > 0
            ? base::Time::FromDeltaSinceWindowsEpoch(
                  base::Microseconds(raw.expires_utc))
            : base::Time();
    const base::Time last_access =
        raw.last_access_utc > 0
            ? base::Time::FromDeltaSinceWindowsEpoch(
                  base::Microseconds(raw.last_access_utc))
            : base::Time::Now();

    net::CookieInclusionStatus status;
    auto canonical = net::CanonicalCookie::CreateSanitizedCookie(
        source_url, raw.name, raw.value,
        is_domain_cookie ? raw.host_key : std::string(), path, creation,
        expiration, last_access, raw.secure, raw.http_only,
        ToCookieSameSite(raw.same_site), net::COOKIE_PRIORITY_DEFAULT,
        std::nullopt, &status);
    if (!canonical) {
      ++result->cookies_failed;
      continue;
    }
    valid_cookies.push_back(
        {std::move(canonical), std::move(source_url)});
  }

  if (valid_cookies.empty()) {
    result->ok = result->error.empty();
    std::move(callback).Run(*result);
    return;
  }

  base::RepeatingClosure barrier = base::BarrierClosure(
      valid_cookies.size(),
      base::BindOnce(
          [](std::shared_ptr<ImportResult> res,
             base::OnceCallback<void(ImportResult)> cb) {
            res->ok = res->error.empty();
            std::move(cb).Run(*res);
          },
          result, std::move(callback)));

  net::CookieOptions cookie_options = net::CookieOptions::MakeAllInclusive();
  for (auto& item : valid_cookies) {
    net::CanonicalCookie copy = *item.cookie;
    cookie_manager->SetCanonicalCookie(
        copy, item.source_url, cookie_options,
        base::BindOnce(
            [](std::shared_ptr<ImportResult> res,
               base::RepeatingClosure done,
               net::CookieAccessResult access_result) {
              if (access_result.status.IsInclude()) {
                ++res->cookies_imported;
              } else {
                ++res->cookies_failed;
              }
              done.Run();
            },
            result, barrier));
  }
}

void AppendBookmarkHtmlNode(const bookmarks::BookmarkNode* node,
                            std::string* out,
                            int indent,
                            int* count) {
  const std::string pad(indent * 4, ' ');
  if (node->is_folder()) {
    if (!node->is_root()) {
      *out += pad + "<DT><H3>" +
              base::EscapeForHTML(base::UTF16ToUTF8(node->GetTitle())) +
              "</H3>\n";
      *out += pad + "<DL><p>\n";
    }
    for (const auto& child : node->children()) {
      AppendBookmarkHtmlNode(child.get(), out,
                             node->is_root() ? indent : indent + 1, count);
    }
    if (!node->is_root()) {
      *out += pad + "</DL><p>\n";
    }
  } else if (node->is_url()) {
    *out += pad + "<DT><A HREF=\"" +
            base::EscapeForHTML(node->url().spec()) + "\">" +
            base::EscapeForHTML(base::UTF16ToUTF8(node->GetTitle())) +
            "</A>\n";
    ++(*count);
  }
}

std::string BuildBookmarksHtml(bookmarks::BookmarkModel* model, int* count) {
  std::string html =
      "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
      "<!-- Browseokay Exported Bookmarks -->\n"
      "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
      "<TITLE>Bookmarks</TITLE>\n"
      "<H1>Bookmarks</H1>\n"
      "<DL><p>\n";
  if (model && model->loaded()) {
    AppendBookmarkHtmlNode(model->bookmark_bar_node(), &html, 1, count);
    AppendBookmarkHtmlNode(model->other_node(), &html, 1, count);
  }
  html += "</DL><p>\n";
  return html;
}

std::string BuildSettingsJson() {
  base::DictValue root;
  if (g_browser_process && g_browser_process->local_state()) {
    PrefService* prefs = g_browser_process->local_state();
    static constexpr char kAgentChannelEnabledKey[] =
        "browseokay.agent_channel.enabled";
    if (prefs->FindPreference(kAgentChannelEnabledKey)) {
      root.Set(kAgentChannelEnabledKey,
               prefs->GetBoolean(kAgentChannelEnabledKey));
    }
    root.Set(kAmbientEffectsEnabledPref,
             prefs->GetBoolean(kAmbientEffectsEnabledPref));
    root.Set(kAgentSpriteEnabledPref,
             prefs->GetBoolean(kAgentSpriteEnabledPref));
    root.Set(kAgentCursorFloatEnabledPref,
             prefs->GetBoolean(kAgentCursorFloatEnabledPref));
    root.Set(kTaskRingSpinEnabledPref,
             prefs->GetBoolean(kTaskRingSpinEnabledPref));
    root.Set(kGlassFrameEnabledPref,
             prefs->GetBoolean(kGlassFrameEnabledPref));
  }
  std::string json;
  base::JSONWriter::WriteWithOptions(
      root, base::JSONWriter::OPTIONS_PRETTY_PRINT, &json);
  return json;
}

std::string BuildCookiesJson(const std::vector<net::CanonicalCookie>& cookies) {
  base::ListValue list;
  for (const auto& c : cookies) {
    base::DictValue d;
    d.Set("name", c.Name());
    d.Set("value", c.Value());
    d.Set("domain", c.Domain());
    d.Set("path", c.Path());
    d.Set("secure", c.SecureAttribute());
    d.Set("httpOnly", c.IsHttpOnly());
    if (!c.ExpiryDate().is_null()) {
      d.Set("expiresUnixSec", c.ExpiryDate().InSecondsFSinceUnixEpoch());
    }
    list.Append(std::move(d));
  }
  std::string json;
  base::JSONWriter::WriteWithOptions(
      list, base::JSONWriter::OPTIONS_PRETTY_PRINT, &json);
  return json;
}

ExportResult WriteExportFilesSync(std::string target_dir,
                                  std::optional<std::string> bookmarks_html,
                                  int bookmarks_count,
                                  std::optional<std::string> settings_json,
                                  std::optional<std::string> cookies_json,
                                  int cookies_count) {
  ExportResult res;
  const base::FilePath dir = base::FilePath::FromUTF8Unsafe(target_dir);
  if (!base::CreateDirectory(dir)) {
    res.error = "无法创建导出目录";
    return res;
  }
  if (bookmarks_html.has_value()) {
    if (!base::WriteFile(dir.Append("bookmarks.html"), *bookmarks_html)) {
      res.error = "写入 bookmarks.html 失败";
      return res;
    }
    res.bookmarks_exported = bookmarks_count;
  }
  if (settings_json.has_value()) {
    if (!base::WriteFile(dir.Append("browseokay-settings.json"),
                         *settings_json)) {
      res.error = "写入 browseokay-settings.json 失败";
      return res;
    }
    res.settings_exported = true;
  }
  if (cookies_json.has_value()) {
    if (!base::WriteFile(dir.Append("cookies.json"), *cookies_json)) {
      res.error = "写入 cookies.json 失败";
      return res;
    }
    res.cookies_exported = cookies_count;
  }
  res.ok = true;
  res.output_dir = dir.AsUTF8Unsafe();
  return res;
}

void FinalizeExport(std::string target_dir,
                    std::optional<std::string> bookmarks_html,
                    int bookmarks_count,
                    std::optional<std::string> settings_json,
                    std::optional<std::vector<net::CanonicalCookie>> cookies,
                    base::OnceCallback<void(ExportResult)> callback) {
  std::optional<std::string> cookies_json;
  int cookies_count = 0;
  if (cookies.has_value()) {
    cookies_count = static_cast<int>(cookies->size());
    cookies_json = BuildCookiesJson(*cookies);
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&WriteExportFilesSync, std::move(target_dir),
                     std::move(bookmarks_html), bookmarks_count,
                     std::move(settings_json), std::move(cookies_json),
                     cookies_count),
      std::move(callback));
}

}  // namespace

DiscoveredBrowser::DiscoveredBrowser() = default;
DiscoveredBrowser::DiscoveredBrowser(const DiscoveredBrowser&) = default;
DiscoveredBrowser& DiscoveredBrowser::operator=(const DiscoveredBrowser&) =
    default;
DiscoveredBrowser::DiscoveredBrowser(DiscoveredBrowser&&) = default;
DiscoveredBrowser& DiscoveredBrowser::operator=(DiscoveredBrowser&&) = default;
DiscoveredBrowser::~DiscoveredBrowser() = default;

ImportOptions::ImportOptions() = default;
ImportOptions::ImportOptions(const ImportOptions&) = default;
ImportOptions& ImportOptions::operator=(const ImportOptions&) = default;
ImportOptions::ImportOptions(ImportOptions&&) = default;
ImportOptions& ImportOptions::operator=(ImportOptions&&) = default;
ImportOptions::~ImportOptions() = default;

ImportResult::ImportResult() = default;
ImportResult::ImportResult(const ImportResult&) = default;
ImportResult& ImportResult::operator=(const ImportResult&) = default;
ImportResult::~ImportResult() = default;

ExportResult::ExportResult() = default;
ExportResult::ExportResult(const ExportResult&) = default;
ExportResult& ExportResult::operator=(const ExportResult&) = default;
ExportResult::~ExportResult() = default;

void DiscoverSourceBrowsersAsync(
    base::OnceCallback<void(std::vector<DiscoveredBrowser>)> callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&DiscoverSourceBrowsersSync), std::move(callback));
}

void ImportBrowserData(Profile* profile,
                       ImportOptions options,
                       base::OnceCallback<void(ImportResult)> callback) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&PrepareImportOnWorker, options),
      base::BindOnce(&OnPreparedImportLoaded, profile, options,
                     std::move(callback)));
}

void ExportProfileData(Profile* profile,
                       ExportOptions options,
                       base::OnceCallback<void(ExportResult)> callback) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile) {
    ExportResult res;
    res.error = "Profile unavailable";
    std::move(callback).Run(res);
    return;
  }

  std::string target_dir = options.target_dir;
  if (target_dir.empty()) {
    @autoreleasepool {
      NSOpenPanel* panel = [NSOpenPanel openPanel];
      panel.canChooseFiles = NO;
      panel.canChooseDirectories = YES;
      panel.canCreateDirectories = YES;
      panel.allowsMultipleSelection = NO;
      panel.prompt = @"导出到此文件夹";
      if ([panel runModal] != NSModalResponseOK || !panel.URL) {
        ExportResult res;
        res.cancelled = true;
        std::move(callback).Run(res);
        return;
      }
      target_dir = base::SysNSStringToUTF8(panel.URL.path);
    }
  }

  std::optional<std::string> bookmarks_html;
  int bookmarks_count = 0;
  if (options.include_bookmarks) {
    bookmarks::BookmarkModel* model =
        BookmarkModelFactory::GetForBrowserContext(profile);
    bookmarks_html = BuildBookmarksHtml(model, &bookmarks_count);
  }

  std::optional<std::string> settings_json;
  if (options.include_settings) {
    settings_json = BuildSettingsJson();
  }

  if (options.include_cookies) {
    if (content::StoragePartition* sp = profile->GetDefaultStoragePartition()) {
      if (network::mojom::CookieManager* cm =
              sp->GetCookieManagerForBrowserProcess()) {
        cm->GetAllCookies(base::BindOnce(
            [](std::string dir, std::optional<std::string> b_html, int b_count,
               std::optional<std::string> s_json,
               base::OnceCallback<void(ExportResult)> cb,
               const std::vector<net::CanonicalCookie>& cookies) {
              FinalizeExport(std::move(dir), std::move(b_html), b_count,
                             std::move(s_json), cookies, std::move(cb));
            },
            std::move(target_dir), std::move(bookmarks_html), bookmarks_count,
            std::move(settings_json), std::move(callback)));
        return;
      }
    }
  }

  FinalizeExport(std::move(target_dir), std::move(bookmarks_html),
                 bookmarks_count, std::move(settings_json), std::nullopt,
                 std::move(callback));
}

}  // namespace browseokay
