// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_QR_SCANNER_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_QR_SCANNER_H_

#include <optional>
#include <string>

#include "base/functional/callback_forward.h"
#include "ui/gfx/geometry/point.h"

namespace content {
class WebContents;
}

namespace browseokay::totp {

struct QrScanResult {
  QrScanResult();
  QrScanResult(const QrScanResult&);
  QrScanResult(QrScanResult&&);
  QrScanResult& operator=(const QrScanResult&);
  QrScanResult& operator=(QrScanResult&&);
  ~QrScanResult();

  std::string otpauth_uri;
  bool found_non_otp_qr = false;
  std::string error;
};

// Captures the rendered surface of `web_contents` (optionally cropped around
// `focus_dip_point` first with automatic full-viewport fallback) and decodes any
// 2FA otpauth:// or otpauth-migration:// QR payload offline on a worker thread.
void CaptureAndScanQrFromWebContents(
    content::WebContents* web_contents,
    std::optional<gfx::Point> focus_dip_point,
    base::OnceCallback<void(QrScanResult)> done);

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_QR_SCANNER_H_
