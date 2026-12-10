// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/totp_qr_scanner.h"

#include <algorithm>
#include <optional>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/browseokay/totp/totp_mac.h"
#endif

namespace browseokay::totp {
namespace {

constexpr int kCropHalfExtentDip = 320;
constexpr int kMaxCaptureWidthPx = 1280;

QrScanResult DecodeQrFromBitmapOnPool(SkBitmap bitmap) {
  QrScanResult out;
  if (bitmap.drawsNothing()) {
    out.error = "未能获取页面画面";
    return out;
  }
#if BUILDFLAG(IS_MAC)
  std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, /*discard_transparency=*/true);
  if (!png || png->empty()) {
    out.error = "未能编码页面截图";
    return out;
  }
  std::vector<std::string> payloads = DecodeQrCodesFromImageBytes(*png);
  if (payloads.empty()) {
    return out;
  }
  for (const std::string& p : payloads) {
    if (base::StartsWith(p, "otpauth://",
                         base::CompareCase::INSENSITIVE_ASCII) ||
        base::StartsWith(p, "otpauth-migration://",
                         base::CompareCase::INSENSITIVE_ASCII)) {
      out.otpauth_uri = p;
      return out;
    }
  }
  out.found_non_otp_qr = true;
  return out;
#else
  out.error = "当前平台暂不支持本地二维码解码";
  return out;
#endif
}

content::RenderWidgetHostView* ResolveCaptureView(
    content::WebContents* web_contents) {
  if (!web_contents) {
    return nullptr;
  }
  if (content::RenderWidgetHostView* rwhv =
          web_contents->GetRenderWidgetHostView()) {
    return rwhv;
  }
  content::RenderFrameHost* rfh = web_contents->GetPrimaryMainFrame();
  return rfh ? rfh->GetView() : nullptr;
}

void RunCaptureStep(base::WeakPtr<content::WebContents> wc_weak,
                    std::optional<gfx::Point> focus_dip_point,
                    base::OnceCallback<void(QrScanResult)> done);

void OnDecodedCropOrFull(base::WeakPtr<content::WebContents> wc_weak,
                         bool can_fallback_to_full,
                         base::OnceCallback<void(QrScanResult)> done,
                         QrScanResult result) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (result.otpauth_uri.empty() && can_fallback_to_full && wc_weak) {
    RunCaptureStep(wc_weak, std::nullopt, std::move(done));
    return;
  }
  std::move(done).Run(std::move(result));
}

void OnSurfaceCopied(base::WeakPtr<content::WebContents> wc_weak,
                     bool can_fallback_to_full,
                     base::OnceCallback<void(QrScanResult)> done,
                     const content::CopyFromSurfaceResult& copy_result) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!copy_result.has_value() || copy_result->bitmap.drawsNothing()) {
    if (can_fallback_to_full && wc_weak) {
      RunCaptureStep(wc_weak, std::nullopt, std::move(done));
      return;
    }
    QrScanResult out;
    out.error = "未能截取当前页面画面";
    std::move(done).Run(std::move(out));
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&DecodeQrFromBitmapOnPool, copy_result->bitmap),
      base::BindOnce(&OnDecodedCropOrFull, wc_weak, can_fallback_to_full,
                     std::move(done)));
}

void RunCaptureStep(base::WeakPtr<content::WebContents> wc_weak,
                    std::optional<gfx::Point> focus_dip_point,
                    base::OnceCallback<void(QrScanResult)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  content::RenderWidgetHostView* rwhv = ResolveCaptureView(wc_weak.get());
  if (!rwhv) {
    QrScanResult out;
    out.error = "当前标签页渲染视图不可用";
    std::move(done).Run(std::move(out));
    return;
  }

  const gfx::Size view_size = rwhv->GetVisibleViewportSize();
  if (view_size.IsEmpty()) {
    QrScanResult out;
    out.error = "当前页面视口不可见";
    std::move(done).Run(std::move(out));
    return;
  }

  const gfx::Rect full_rect(view_size);
  gfx::Rect src_rect = full_rect;
  const bool cropped = focus_dip_point.has_value();
  if (cropped) {
    src_rect = gfx::Rect(focus_dip_point->x() - kCropHalfExtentDip,
                         focus_dip_point->y() - kCropHalfExtentDip,
                         kCropHalfExtentDip * 2, kCropHalfExtentDip * 2);
    src_rect.Intersect(full_rect);
    if (src_rect.IsEmpty()) {
      src_rect = full_rect;
    }
  }

  gfx::Size output_size = src_rect.size();
  const float scale = std::clamp(rwhv->GetDeviceScaleFactor(), 1.0f, 2.0f);
  int target_w = static_cast<int>(output_size.width() * scale);
  int target_h = static_cast<int>(output_size.height() * scale);
  if (target_w > kMaxCaptureWidthPx && target_w > 0) {
    target_h =
        std::max(1, target_h * kMaxCaptureWidthPx / std::max(1, target_w));
    target_w = kMaxCaptureWidthPx;
  }
  output_size = gfx::Size(std::max(1, target_w), std::max(1, target_h));

  rwhv->CopyFromSurface(
      src_rect, output_size, base::Seconds(2),
      base::BindOnce(&OnSurfaceCopied, wc_weak, cropped && src_rect != full_rect,
                     std::move(done)));
}

}  // namespace

QrScanResult::QrScanResult() = default;
QrScanResult::QrScanResult(const QrScanResult&) = default;
QrScanResult::QrScanResult(QrScanResult&&) = default;
QrScanResult& QrScanResult::operator=(const QrScanResult&) = default;
QrScanResult& QrScanResult::operator=(QrScanResult&&) = default;
QrScanResult::~QrScanResult() = default;

void CaptureAndScanQrFromWebContents(
    content::WebContents* web_contents,
    std::optional<gfx::Point> focus_dip_point,
    base::OnceCallback<void(QrScanResult)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!web_contents) {
    QrScanResult out;
    out.error = "当前标签页不可用";
    std::move(done).Run(std::move(out));
    return;
  }
  RunCaptureStep(web_contents->GetWeakPtr(), focus_dip_point, std::move(done));
}

}  // namespace browseokay::totp
