// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_AGENT_WORKSPACE_COMMANDS_H_
#define CHROME_BROWSER_BROWSEOKAY_AGENT_WORKSPACE_COMMANDS_H_

#include "base/values.h"

namespace browseokay::workspace {

// New Tab Page (NTP) workspace commands (green tier).
base::Value NtpGetState(const base::ListValue& params);
base::Value NtpSaveState(const base::ListValue& params);

// Bookmarks CRUD commands (green tier).
base::Value BookmarksList(const base::ListValue& params);
base::Value BookmarksAdd(const base::ListValue& params);
base::Value BookmarksUpdate(const base::ListValue& params);
base::Value BookmarksMove(const base::ListValue& params);
base::Value BookmarksRemove(const base::ListValue& params);

// Allowlisted green-tier browser preferences.
base::Value PrefsList(const base::ListValue& params);
base::Value PrefsGet(const base::ListValue& params);
base::Value PrefsSet(const base::ListValue& params);

}  // namespace browseokay::workspace

#endif  // CHROME_BROWSER_BROWSEOKAY_AGENT_WORKSPACE_COMMANDS_H_
