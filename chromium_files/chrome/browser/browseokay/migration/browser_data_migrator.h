// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_MIGRATION_BROWSER_DATA_MIGRATOR_H_
#define CHROME_BROWSER_BROWSEOKAY_MIGRATION_BROWSER_DATA_MIGRATOR_H_

#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"

class Profile;

namespace browseokay {

struct DiscoveredBrowser {
  DiscoveredBrowser();
  DiscoveredBrowser(const DiscoveredBrowser&);
  DiscoveredBrowser& operator=(const DiscoveredBrowser&);
  DiscoveredBrowser(DiscoveredBrowser&&);
  DiscoveredBrowser& operator=(DiscoveredBrowser&&);
  ~DiscoveredBrowser();

  std::string id;
  std::string browser_name;
  std::string profile_name;
  std::string profile_dir;
  std::string keychain_service;
  std::string keychain_account;
  std::string kind;  // "chromium" or "safari"
  bool has_cookies = false;
  bool has_bookmarks = false;
  bool has_history = false;
};

struct ImportOptions {
  ImportOptions();
  ImportOptions(const ImportOptions&);
  ImportOptions& operator=(const ImportOptions&);
  ImportOptions(ImportOptions&&);
  ImportOptions& operator=(ImportOptions&&);
  ~ImportOptions();

  std::string browser_name;
  std::string profile_dir;
  std::string kind;  // "chromium" or "safari"
  std::string keychain_service;
  std::string keychain_account;
  bool import_cookies = true;
  bool import_bookmarks = true;
  bool import_history = false;
  // Optional test override to skip macOS Keychain lookup in automated tests.
  std::string test_passphrase;
};

struct ImportResult {
  ImportResult();
  ImportResult(const ImportResult&);
  ImportResult& operator=(const ImportResult&);
  ~ImportResult();

  bool ok = false;
  bool keychain_denied = false;
  int cookies_imported = 0;
  int cookies_failed = 0;
  int bookmarks_imported = 0;
  int history_imported = 0;
  std::string error;
};

struct ExportOptions {
  bool include_bookmarks = true;
  bool include_settings = true;
  bool include_cookies = false;
  // Optional output directory override; when empty, shows NSOpenPanel picker.
  std::string target_dir;
};

struct ExportResult {
  ExportResult();
  ExportResult(const ExportResult&);
  ExportResult& operator=(const ExportResult&);
  ~ExportResult();

  bool ok = false;
  bool cancelled = false;
  int bookmarks_exported = 0;
  int cookies_exported = 0;
  bool settings_exported = false;
  std::string output_dir;
  std::string error;
};

// Scans standard macOS user data directories for installed browsers & profiles.
void DiscoverSourceBrowsersAsync(
    base::OnceCallback<void(std::vector<DiscoveredBrowser>)> callback);

// Imports selected data (cookies/sessions, bookmarks, history) from a source
// browser profile into |profile|.
void ImportBrowserData(Profile* profile,
                       ImportOptions options,
                       base::OnceCallback<void(ImportResult)> callback);

// Exports Browseokay profile data (bookmarks.html, browseokay-settings.json,
// optional cookies.json) into a chosen or specified directory.
void ExportProfileData(Profile* profile,
                       ExportOptions options,
                       base::OnceCallback<void(ExportResult)> callback);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_MIGRATION_BROWSER_DATA_MIGRATOR_H_
