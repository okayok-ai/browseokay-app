// Copyright 2026 Browseokay Authors
// Free HIBP k-anonymity password leak detection (single and bulk checks).

#ifndef COMPONENTS_PASSWORD_MANAGER_CORE_BROWSER_LEAK_DETECTION_HIBP_LEAK_CHECK_H_
#define COMPONENTS_PASSWORD_MANAGER_CORE_BROWSER_LEAK_DETECTION_HIBP_LEAK_CHECK_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "build/build_config.h"
#include "components/password_manager/core/browser/leak_detection/leak_detection_check.h"

#if !BUILDFLAG(IS_ANDROID)
#include "components/password_manager/core/browser/leak_detection/bulk_leak_check.h"
#endif  // !BUILDFLAG(IS_ANDROID)

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}  // namespace network

namespace password_manager {

class BulkLeakCheckDelegateInterface;

// Single-credential leak check backed by Have I Been Pwned k-anonymity range
// API (sends only the first 5 hex characters of the SHA-1 password hash).
class HibpLeakDetectionCheck : public LeakDetectionCheck {
 public:
  explicit HibpLeakDetectionCheck(
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory);

  HibpLeakDetectionCheck(const HibpLeakDetectionCheck&) = delete;
  HibpLeakDetectionCheck& operator=(const HibpLeakDetectionCheck&) = delete;

  ~HibpLeakDetectionCheck() override;

  // LeakDetectionCheck:
  void Start(LeakDetectionInitiator initiator,
             const PasswordForm& credentials,
             LeakDetectionCallback callback) override;

 private:
  void OnRangeResponse(std::string suffix,
                       std::optional<std::string> response_body);

  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  std::unique_ptr<network::SimpleURLLoader> url_loader_;
  LeakDetectionCallback callback_;
  base::WeakPtrFactory<HibpLeakDetectionCheck> weak_factory_{this};
};

#if !BUILDFLAG(IS_ANDROID)
// Bulk password checkup backed by HIBP k-anonymity with per-prefix response
// caching and bounded concurrency.
class HibpBulkLeakCheck : public BulkLeakCheck {
 public:
  HibpBulkLeakCheck(
      BulkLeakCheckDelegateInterface* delegate,
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory);

  HibpBulkLeakCheck(const HibpBulkLeakCheck&) = delete;
  HibpBulkLeakCheck& operator=(const HibpBulkLeakCheck&) = delete;

  ~HibpBulkLeakCheck() override;

  // BulkLeakCheck:
  void CheckCredentials(LeakDetectionInitiator initiator,
                        std::vector<LeakCheckCredential> credentials) override;
  size_t GetPendingChecksCount() const override;

 private:
  struct PendingItem {
    PendingItem(LeakCheckCredential c, std::string p, std::string s);
    PendingItem(PendingItem&&);
    PendingItem& operator=(PendingItem&&);
    ~PendingItem();

    LeakCheckCredential credential;
    std::string prefix;
    std::string suffix;
  };

  struct InFlightBatch {
    InFlightBatch();
    ~InFlightBatch();

    std::string prefix;
    std::unique_ptr<network::SimpleURLLoader> loader;
    std::vector<PendingItem> items;
  };

  void PumpQueue();
  void OnPrefixResponse(InFlightBatch* batch_ptr,
                        std::optional<std::string> response_body);

  raw_ptr<BulkLeakCheckDelegateInterface> delegate_;
  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  base::circular_deque<PendingItem> pending_queue_;
  std::vector<std::unique_ptr<InFlightBatch>> in_flight_;
  std::map<std::string, std::string> prefix_cache_;
  bool pumping_ = false;
  base::WeakPtrFactory<HibpBulkLeakCheck> weak_factory_{this};
};
#endif  // !BUILDFLAG(IS_ANDROID)

}  // namespace password_manager

#endif  // COMPONENTS_PASSWORD_MANAGER_CORE_BROWSER_LEAK_DETECTION_HIBP_LEAK_CHECK_H_
