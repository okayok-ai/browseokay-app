// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_MAC_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_MAC_H_

#include <cstdint>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/callback_forward.h"

namespace browseokay::totp {

// Decodes all QR code string payloads found inside raw image bytes (PNG/JPEG/WebP)
// using macOS Vision.framework locally (zero network traffic).
// Safe to call from a background worker thread.
std::vector<std::string> DecodeQrCodesFromImageBytes(
    base::span<const uint8_t> image_bytes);

// Prompts the user via macOS LocalAuthentication (Touch ID / Apple Watch /
// login password) and invokes `done` on the UI thread.
void AuthenticateWithTouchId(
    const std::string& reason,
    base::OnceCallback<void(bool authorized, std::string error)> done);

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_MAC_H_
