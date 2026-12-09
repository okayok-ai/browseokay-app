// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/totp_mac.h"

#import <Foundation/Foundation.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <Vision/Vision.h>

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/strings/sys_string_conversions.h"
#include "content/public/browser/browser_thread.h"

namespace browseokay::totp {

std::vector<std::string> DecodeQrCodesFromImageBytes(
    base::span<const uint8_t> image_bytes) {
  std::vector<std::string> payloads;
  if (image_bytes.empty()) {
    return payloads;
  }

  @autoreleasepool {
    NSData* data = [NSData dataWithBytes:image_bytes.data()
                                  length:image_bytes.size()];
    if (!data) {
      return payloads;
    }

    VNDetectBarcodesRequest* request = [[VNDetectBarcodesRequest alloc] init];
    request.symbologies = @[ VNBarcodeSymbologyQR ];

    VNImageRequestHandler* handler =
        [[VNImageRequestHandler alloc] initWithData:data options:@{}];
    NSError* error = nil;
    if (![handler performRequests:@[ request ] error:&error] || error) {
      return payloads;
    }

    for (VNBarcodeObservation* obs in request.results) {
      NSString* str = obs.payloadStringValue;
      if (str && str.length > 0) {
        payloads.push_back(base::SysNSStringToUTF8(str));
      }
    }
  }
  return payloads;
}

void AuthenticateWithTouchId(
    const std::string& reason,
    base::OnceCallback<void(bool authorized, std::string error)> done) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto ui_runner = content::GetUIThreadTaskRunner({});
  auto cb_holder =
      std::make_shared<base::OnceCallback<void(bool, std::string)>>(
          std::move(done));

  @autoreleasepool {
    LAContext* context = [[LAContext alloc] init];
    NSError* can_eval_error = nil;
    if (![context canEvaluatePolicy:LAPolicyDeviceOwnerAuthentication
                              error:&can_eval_error]) {
      std::string msg = can_eval_error
                            ? base::SysNSStringToUTF8(
                                  can_eval_error.localizedDescription)
                            : "当前设备不支持 Touch ID 或系统密码验证";
      ui_runner->PostTask(
          FROM_HERE, base::BindOnce(
                         [](std::shared_ptr<base::OnceCallback<void(bool, std::string)>> holder,
                            std::string err_msg) {
                           if (holder && *holder) {
                             std::move(*holder).Run(false, std::move(err_msg));
                           }
                         },
                         cb_holder, std::move(msg)));
      return;
    }

    NSString* ns_reason = base::SysUTF8ToNSString(
        reason.empty() ? "验证身份以使用 2FA 验证器" : reason);
    [context evaluatePolicy:LAPolicyDeviceOwnerAuthentication
            localizedReason:ns_reason
                      reply:^(BOOL success, NSError* eval_error) {
                        std::string err_msg;
                        if (!success) {
                          err_msg = eval_error
                                        ? base::SysNSStringToUTF8(
                                              eval_error.localizedDescription)
                                        : "用户取消了身份验证";
                        }
                        ui_runner->PostTask(
                            FROM_HERE,
                            base::BindOnce(
                                [](std::shared_ptr<base::OnceCallback<void(
                                       bool, std::string)>> holder,
                                   bool ok, std::string err) {
                                  if (holder && *holder) {
                                    std::move(*holder).Run(ok, std::move(err));
                                  }
                                },
                                cb_holder, success == YES, std::move(err_msg)));
                      }];
  }
}

}  // namespace browseokay::totp
