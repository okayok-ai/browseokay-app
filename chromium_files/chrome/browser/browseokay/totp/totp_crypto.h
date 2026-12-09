// Copyright 2026 Okayok AI

#ifndef CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_CRYPTO_H_
#define CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_CRYPTO_H_

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"

namespace browseokay::totp {

enum class TotpAlgorithm {
  kSha1,
  kSha256,
  kSha512,
};

struct TotpEntry {
  TotpEntry();
  TotpEntry(const TotpEntry&);
  TotpEntry(TotpEntry&&);
  TotpEntry& operator=(const TotpEntry&);
  TotpEntry& operator=(TotpEntry&&);
  ~TotpEntry();

  std::string id;
  std::string issuer;
  std::string account;
  std::string secret_base32;
  int digits = 6;
  int period = 30;
  TotpAlgorithm algorithm = TotpAlgorithm::kSha1;
  std::vector<std::string> domains;
  std::string notes;
  int64_t created_at_ms = 0;
  int64_t updated_at_ms = 0;
  int64_t cloud_version = 0;
  bool dirty = false;
  bool deleted = false;
};

struct TotpCodeResult {
  std::string code;
  std::string next_code;
  int remaining_seconds = 30;
  int period = 30;
};

struct EncryptedBlob {
  std::string nonce_b64;
  std::string ciphertext_b64;
};

std::string AlgorithmToString(TotpAlgorithm algo);
TotpAlgorithm AlgorithmFromString(std::string_view value);

// RFC 4648 Base32 encode/decode (decode ignores spaces/hyphens and case).
std::optional<std::vector<uint8_t>> Base32Decode(std::string_view input);
std::string Base32Encode(base::span<const uint8_t> bytes);

// RFC 6238 TOTP computation using BoringSSL HMAC.
std::optional<TotpCodeResult> ComputeTotp(const TotpEntry& entry,
                                          int64_t unix_time_seconds);

// Parsers and serializer for otpauth:// and otpauth-migration:// URIs.
std::optional<TotpEntry> ParseOtpAuthUri(std::string_view uri);
std::vector<TotpEntry> ParseOtpAuthMigrationUri(std::string_view uri);
std::string SerializeOtpAuthUri(const TotpEntry& entry);

// E2EE Vault cryptographic primitives (PBKDF2-SHA256 + AES-256-GCM).
std::array<uint8_t, 32> DeriveKeyPbkdf2Sha256(std::string_view secret,
                                               base::span<const uint8_t> salt,
                                               int iterations);
std::string GenerateRecoveryKey();
std::string GenerateRandomId();
std::string NormalizeRecoveryKey(std::string_view input);

std::optional<EncryptedBlob> Aes256GcmEncrypt(
    base::span<const uint8_t> key32,
    std::string_view plaintext,
    std::string_view aad);
std::optional<std::string> Aes256GcmDecrypt(
    base::span<const uint8_t> key32,
    std::string_view nonce_b64,
    std::string_view ciphertext_b64,
    std::string_view aad);

// Verifies RFC 6238 vectors (SHA1/SHA256/SHA512), Base32, URI parsers, and
// PBKDF2 + AES-256-GCM wrap/unwrap round-trip.
bool RunTotpCryptoSelfTest(std::string* error_out);

}  // namespace browseokay::totp

#endif  // CHROME_BROWSER_BROWSEOKAY_TOTP_TOTP_CRYPTO_H_
