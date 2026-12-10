// Copyright 2026 Browseokay Authors
// Free HIBP k-anonymity password leak detection (single and bulk checks).

#include "components/password_manager/core/browser/leak_detection/hibp_leak_check.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/hash/sha1.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "components/password_manager/core/browser/leak_detection/bulk_leak_check_delegate_interface.h"
#include "components/password_manager/core/browser/password_form.h"
#include "net/base/load_flags.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace password_manager {

namespace {

constexpr char kHibpRangeUrlPrefix[] = "https://api.pwnedpasswords.com/range/";
constexpr size_t kMaxResponseBytes = 512 * 1024;
constexpr size_t kMaxConcurrentBulkRequests = 4;

constexpr net::NetworkTrafficAnnotationTag kHibpTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_hibp_leak_detection", R"(
      semantics {
        sender: "Browseokay Password Leak Detection"
        description:
          "Checks whether a password has appeared in public data breaches "
          "using the Have I Been Pwned k-anonymity range API. Only the first "
          "5 hexadecimal characters of the SHA-1 hash are sent."
        trigger:
          "User logs in with a saved password or runs Password Checkup."
        data:
          "First 5 characters of a SHA-1 password hash."
        destination: OTHER
        destination_other: "api.pwnedpasswords.com"
      }
      policy {
        cookies_allowed: NO
        setting:
          "Users can disable password leak detection in Password Manager "
          "settings."
      })");

void SplitSha1Hex(std::u16string_view password_16,
                  std::string* out_prefix,
                  std::string* out_suffix) {
  std::string utf8 = base::UTF16ToUTF8(password_16);
  std::string sha1_raw = base::SHA1HashString(utf8);
  std::string hex = base::HexEncode(sha1_raw);
  DCHECK_EQ(hex.size(), 40u);
  *out_prefix = hex.substr(0, 5);
  *out_suffix = hex.substr(5);
}

bool IsSuffixLeaked(std::string_view range_body, std::string_view suffix) {
  std::vector<std::string_view> lines = base::SplitStringPiece(
      range_body, "\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  for (std::string_view line : lines) {
    size_t colon = line.find(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    std::string_view candidate_suffix = line.substr(0, colon);
    if (!base::EqualsCaseInsensitiveASCII(candidate_suffix, suffix)) {
      continue;
    }
    int64_t count = 0;
    if (base::StringToInt64(line.substr(colon + 1), &count) && count > 0) {
      return true;
    }
  }
  return false;
}

std::unique_ptr<network::SimpleURLLoader> CreateRangeLoader(
    const std::string& prefix) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(base::StrCat({kHibpRangeUrlPrefix, prefix}));
  request->method = "GET";
  request->load_flags = net::LOAD_DISABLE_CACHE;
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Add-Padding", "true");
  request->headers.SetHeader("User-Agent", "Browseokay");

  auto loader =
      network::SimpleURLLoader::Create(std::move(request), kHibpTrafficAnnotation);
  loader->SetTimeoutDuration(base::Seconds(15));
  return loader;
}

LeakDetectionError ClassifyError(const network::SimpleURLLoader* loader) {
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    int code = loader->ResponseInfo()->headers->response_code();
    if (code == 429) {
      return LeakDetectionError::kQuotaLimit;
    }
    if (code >= 400) {
      return LeakDetectionError::kInvalidServerResponse;
    }
  }
  return LeakDetectionError::kNetworkError;
}

}  // namespace

HibpLeakDetectionCheck::HibpLeakDetectionCheck(
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory)
    : url_loader_factory_(std::move(url_loader_factory)) {
  DCHECK(url_loader_factory_);
}

HibpLeakDetectionCheck::~HibpLeakDetectionCheck() = default;

void HibpLeakDetectionCheck::Start(LeakDetectionInitiator initiator,
                                   const PasswordForm& credentials,
                                   LeakDetectionCallback callback) {
  DCHECK(!url_loader_);
  DCHECK(callback);

  std::u16string password = credentials.password_value.value();
  if (password.empty()) {
    std::move(callback).Run(IsLeaked(false));
    return;
  }

  std::string prefix;
  std::string suffix;
  SplitSha1Hex(password, &prefix, &suffix);

  callback_ = std::move(callback);
  url_loader_ = CreateRangeLoader(prefix);
  url_loader_->DownloadToString(
      url_loader_factory_.get(),
      base::BindOnce(&HibpLeakDetectionCheck::OnRangeResponse,
                     weak_factory_.GetWeakPtr(), std::move(suffix)),
      kMaxResponseBytes);
}

void HibpLeakDetectionCheck::OnRangeResponse(
    std::string suffix,
    std::optional<std::string> response_body) {
  std::unique_ptr<network::SimpleURLLoader> loader = std::move(url_loader_);
  if (!response_body || (loader && loader->NetError() != net::OK)) {
    std::move(callback_).Run(base::unexpected(ClassifyError(loader.get())));
    return;
  }
  std::move(callback_).Run(IsLeaked(IsSuffixLeaked(*response_body, suffix)));
}

#if !BUILDFLAG(IS_ANDROID)

HibpBulkLeakCheck::PendingItem::PendingItem(LeakCheckCredential c,
                                            std::string p,
                                            std::string s)
    : credential(std::move(c)), prefix(std::move(p)), suffix(std::move(s)) {}

HibpBulkLeakCheck::PendingItem::PendingItem(PendingItem&&) = default;
HibpBulkLeakCheck::PendingItem& HibpBulkLeakCheck::PendingItem::operator=(
    PendingItem&&) = default;
HibpBulkLeakCheck::PendingItem::~PendingItem() = default;

HibpBulkLeakCheck::InFlightBatch::InFlightBatch() = default;
HibpBulkLeakCheck::InFlightBatch::~InFlightBatch() = default;

HibpBulkLeakCheck::HibpBulkLeakCheck(
    BulkLeakCheckDelegateInterface* delegate,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory)
    : delegate_(delegate),
      url_loader_factory_(std::move(url_loader_factory)) {
  DCHECK(delegate_);
  DCHECK(url_loader_factory_);
}

HibpBulkLeakCheck::~HibpBulkLeakCheck() = default;

void HibpBulkLeakCheck::CheckCredentials(
    LeakDetectionInitiator initiator,
    std::vector<LeakCheckCredential> credentials) {
  base::WeakPtr<HibpBulkLeakCheck> weak_this = weak_factory_.GetWeakPtr();

  for (auto& c : credentials) {
    if (c.password().empty()) {
      delegate_->OnFinishedCredential(std::move(c), IsLeaked(false));
      if (!weak_this) {
        return;
      }
      continue;
    }
    std::string prefix;
    std::string suffix;
    SplitSha1Hex(c.password().value(), &prefix, &suffix);
    pending_queue_.emplace_back(std::move(c), std::move(prefix),
                                std::move(suffix));
  }

  PumpQueue();
}

size_t HibpBulkLeakCheck::GetPendingChecksCount() const {
  size_t count = pending_queue_.size();
  for (const auto& batch : in_flight_) {
    count += batch->items.size();
  }
  return count;
}

void HibpBulkLeakCheck::PumpQueue() {
  if (pumping_) {
    return;
  }
  pumping_ = true;
  base::WeakPtr<HibpBulkLeakCheck> weak_this = weak_factory_.GetWeakPtr();

  while (!pending_queue_.empty()) {
    PendingItem& front = pending_queue_.front();

    // 1. Resolve immediately from in-memory prefix cache if available.
    auto cache_it = prefix_cache_.find(front.prefix);
    if (cache_it != prefix_cache_.end()) {
      PendingItem item = std::move(front);
      pending_queue_.pop_front();
      bool leaked = IsSuffixLeaked(cache_it->second, item.suffix);
      delegate_->OnFinishedCredential(std::move(item.credential),
                                      IsLeaked(leaked));
      if (!weak_this) {
        return;
      }
      continue;
    }

    // 2. Attach to an already in-flight request for the same prefix.
    auto inflight_it = std::ranges::find_if(
        in_flight_, [&front](const std::unique_ptr<InFlightBatch>& b) {
          return b->prefix == front.prefix;
        });
    if (inflight_it != in_flight_.end()) {
      (*inflight_it)->items.push_back(std::move(front));
      pending_queue_.pop_front();
      continue;
    }

    // 3. Otherwise start a new request if under concurrency cap.
    if (in_flight_.size() >= kMaxConcurrentBulkRequests) {
      break;
    }

    PendingItem item = std::move(front);
    pending_queue_.pop_front();

    auto batch = std::make_unique<InFlightBatch>();
    batch->prefix = item.prefix;
    batch->items.push_back(std::move(item));
    batch->loader = CreateRangeLoader(batch->prefix);

    InFlightBatch* raw_batch = batch.get();
    network::SimpleURLLoader* raw_loader = batch->loader.get();
    in_flight_.push_back(std::move(batch));

    raw_loader->DownloadToString(
        url_loader_factory_.get(),
        base::BindOnce(&HibpBulkLeakCheck::OnPrefixResponse,
                       weak_factory_.GetWeakPtr(), raw_batch),
        kMaxResponseBytes);
  }

  if (weak_this) {
    pumping_ = false;
  }
}

void HibpBulkLeakCheck::OnPrefixResponse(
    InFlightBatch* batch_ptr,
    std::optional<std::string> response_body) {
  auto it = std::ranges::find_if(
      in_flight_,
      [batch_ptr](const std::unique_ptr<InFlightBatch>& b) {
        return b.get() == batch_ptr;
      });
  if (it == in_flight_.end()) {
    return;
  }

  std::unique_ptr<InFlightBatch> batch = std::move(*it);
  in_flight_.erase(it);

  base::WeakPtr<HibpBulkLeakCheck> weak_this = weak_factory_.GetWeakPtr();

  if (!response_body || (batch->loader && batch->loader->NetError() != net::OK)) {
    LeakDetectionError err = ClassifyError(batch->loader.get());
    // Consume one error per failed batch; remaining items in the batch won't
    // block queue teardown.
    batch->items.clear();
    delegate_->OnError(err);
    if (!weak_this) {
      return;
    }
    PumpQueue();
    return;
  }

  prefix_cache_[batch->prefix] = *response_body;
  for (auto& item : batch->items) {
    bool leaked = IsSuffixLeaked(*response_body, item.suffix);
    delegate_->OnFinishedCredential(std::move(item.credential),
                                    IsLeaked(leaked));
    if (!weak_this) {
      return;
    }
  }

  PumpQueue();
}

#endif  // !BUILDFLAG(IS_ANDROID)

}  // namespace password_manager
