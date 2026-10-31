// Copyright 2026 Okayok AI
// SessionService window extra_data keys for stable Space ids (design §5.4).

#ifndef CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SESSION_KEYS_H_
#define CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SESSION_KEYS_H_

namespace browseokay::space_session {

// Stored via SessionService::AddWindowExtraData so claimTaskSpace ids survive
// restart. Values are plain ASCII strings.
inline constexpr char kSpaceIdKey[] = "browseokay.space_id";
inline constexpr char kSpaceNameKey[] = "browseokay.space_name";
inline constexpr char kSpaceCreatedByKey[] = "browseokay.space_created_by";
inline constexpr char kSpaceOwnershipKey[] = "browseokay.space_ownership";

}  // namespace browseokay::space_session

#endif  // CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SESSION_KEYS_H_
