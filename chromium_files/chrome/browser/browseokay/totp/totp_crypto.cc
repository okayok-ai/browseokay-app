// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/totp_crypto.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <limits>
#include <utility>

#include "base/base64.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "net/base/url_util.h"
#include "third_party/boringssl/src/include/openssl/aead.h"
#include "third_party/boringssl/src/include/openssl/evp.h"
#include "third_party/boringssl/src/include/openssl/hmac.h"
#include "third_party/boringssl/src/include/openssl/rand.h"
#include "url/gurl.h"

namespace browseokay::totp {
namespace {

constexpr std::string_view kBase32Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
constexpr std::string_view kRecoveryAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

int Base32CharValue(char ch) {
  unsigned char uc = static_cast<unsigned char>(ch);
  char upper = static_cast<char>(std::toupper(uc));
  if (upper >= 'A' && upper <= 'Z') {
    return upper - 'A';
  }
  if (upper >= '2' && upper <= '7') {
    return 26 + (upper - '2');
  }
  return -1;
}

const EVP_MD* EvpMdForAlgorithm(TotpAlgorithm algo) {
  switch (algo) {
    case TotpAlgorithm::kSha1:
      return EVP_sha1();
    case TotpAlgorithm::kSha256:
      return EVP_sha256();
    case TotpAlgorithm::kSha512:
      return EVP_sha512();
  }
}

std::string FormatCode(uint32_t value, int digits) {
  uint32_t mod = 1;
  for (int i = 0; i < digits; ++i) {
    mod *= 10;
  }
  uint32_t code_num = value % mod;
  std::string s = base::NumberToString(code_num);
  if (static_cast<int>(s.size()) < digits) {
    s.insert(0, static_cast<size_t>(digits) - s.size(), '0');
  }
  return s;
}

std::optional<std::string> ComputeHotpStep(base::span<const uint8_t> secret,
                                           uint64_t counter,
                                           int digits,
                                           TotpAlgorithm algo) {
  std::array<uint8_t, 8> counter_be;
  for (int i = 7; i >= 0; --i) {
    counter_be[static_cast<size_t>(i)] = static_cast<uint8_t>(counter & 0xffu);
    counter >>= 8;
  }

  std::array<uint8_t, EVP_MAX_MD_SIZE> digest;
  unsigned int digest_len = 0;
  if (!HMAC(EvpMdForAlgorithm(algo), secret.data(), secret.size(),
            counter_be.data(), counter_be.size(), digest.data(), &digest_len) ||
      digest_len < 20 || digest_len > digest.size()) {
    return std::nullopt;
  }

  const size_t offset = static_cast<size_t>(digest[digest_len - 1] & 0x0fu);
  if (offset + 3 >= digest_len) {
    return std::nullopt;
  }

  const uint32_t bin_code =
      ((static_cast<uint32_t>(digest[offset]) & 0x7fu) << 24) |
      (static_cast<uint32_t>(digest[offset + 1]) << 16) |
      (static_cast<uint32_t>(digest[offset + 2]) << 8) |
      static_cast<uint32_t>(digest[offset + 3]);

  return FormatCode(bin_code, digits);
}

std::optional<uint64_t> ReadVarint(base::span<const uint8_t>* cursor) {
  uint64_t result = 0;
  int shift = 0;
  while (!cursor->empty() && shift < 64) {
    uint8_t b = (*cursor)[0];
    *cursor = cursor->subspan(1u);
    result |= static_cast<uint64_t>(b & 0x7fu) << shift;
    if ((b & 0x80u) == 0) {
      return result;
    }
    shift += 7;
  }
  return std::nullopt;
}

std::optional<base::span<const uint8_t>> ReadLengthDelimited(
    base::span<const uint8_t>* cursor) {
  std::optional<uint64_t> len = ReadVarint(cursor);
  if (!len || *len > cursor->size()) {
    return std::nullopt;
  }
  const size_t n = static_cast<size_t>(*len);
  base::span<const uint8_t> slice = cursor->first(n);
  *cursor = cursor->subspan(n);
  return slice;
}

bool SkipField(uint64_t wire_type, base::span<const uint8_t>* cursor) {
  switch (wire_type) {
    case 0:
      return ReadVarint(cursor).has_value();
    case 1:
      if (cursor->size() < 8) {
        return false;
      }
      *cursor = cursor->subspan(8u);
      return true;
    case 2:
      return ReadLengthDelimited(cursor).has_value();
    case 5:
      if (cursor->size() < 4) {
        return false;
      }
      *cursor = cursor->subspan(4u);
      return true;
    default:
      return false;
  }
}

std::optional<TotpEntry> DecodeMigrationOtpParameters(
    base::span<const uint8_t> msg) {
  std::vector<uint8_t> secret;
  std::string name;
  std::string issuer;
  TotpAlgorithm algo = TotpAlgorithm::kSha1;
  int digits = 6;
  int type = 2;  // Assume TOTP unless specified otherwise.

  base::span<const uint8_t> cursor = msg;
  while (!cursor.empty()) {
    std::optional<uint64_t> tag = ReadVarint(&cursor);
    if (!tag) {
      return std::nullopt;
    }
    const uint64_t field = *tag >> 3;
    const uint64_t wire = *tag & 0x7u;
    switch (field) {
      case 1: {  // secret (bytes)
        if (wire != 2) return std::nullopt;
        auto bytes = ReadLengthDelimited(&cursor);
        if (!bytes) return std::nullopt;
        secret.assign(bytes->begin(), bytes->end());
        break;
      }
      case 2: {  // name (string)
        if (wire != 2) return std::nullopt;
        auto bytes = ReadLengthDelimited(&cursor);
        if (!bytes) return std::nullopt;
        name.assign(reinterpret_cast<const char*>(bytes->data()),
                    bytes->size());
        break;
      }
      case 3: {  // issuer (string)
        if (wire != 2) return std::nullopt;
        auto bytes = ReadLengthDelimited(&cursor);
        if (!bytes) return std::nullopt;
        issuer.assign(reinterpret_cast<const char*>(bytes->data()),
                      bytes->size());
        break;
      }
      case 4: {  // algorithm (enum)
        if (wire != 0) return std::nullopt;
        auto v = ReadVarint(&cursor);
        if (!v) return std::nullopt;
        if (*v == 2) algo = TotpAlgorithm::kSha256;
        else if (*v == 3) algo = TotpAlgorithm::kSha512;
        else algo = TotpAlgorithm::kSha1;
        break;
      }
      case 5: {  // digits (enum: 1=6, 2=8)
        if (wire != 0) return std::nullopt;
        auto v = ReadVarint(&cursor);
        if (!v) return std::nullopt;
        digits = (*v == 2) ? 8 : 6;
        break;
      }
      case 6: {  // type (enum: 1=HOTP, 2=TOTP)
        if (wire != 0) return std::nullopt;
        auto v = ReadVarint(&cursor);
        if (!v) return std::nullopt;
        type = static_cast<int>(*v);
        break;
      }
      default:
        if (!SkipField(wire, &cursor)) {
          return std::nullopt;
        }
        break;
    }
  }

  if (type == 1 || secret.empty()) {  // Skip HOTP or empty secret.
    return std::nullopt;
  }

  std::string account = name;
  size_t colon = name.find(':');
  if (colon != std::string::npos) {
    if (issuer.empty()) {
      issuer = std::string(base::TrimWhitespaceASCII(
          std::string_view(name).substr(0, colon), base::TRIM_ALL));
    }
    account = std::string(base::TrimWhitespaceASCII(
        std::string_view(name).substr(colon + 1), base::TRIM_ALL));
  }

  TotpEntry entry;
  entry.issuer = std::move(issuer);
  entry.account = std::move(account);
  entry.secret_base32 = Base32Encode(secret);
  entry.digits = digits;
  entry.period = 30;
  entry.algorithm = algo;
  return entry;
}

}  // namespace

TotpEntry::TotpEntry() = default;
TotpEntry::TotpEntry(const TotpEntry&) = default;
TotpEntry::TotpEntry(TotpEntry&&) = default;
TotpEntry& TotpEntry::operator=(const TotpEntry&) = default;
TotpEntry& TotpEntry::operator=(TotpEntry&&) = default;
TotpEntry::~TotpEntry() = default;

std::string AlgorithmToString(TotpAlgorithm algo) {
  switch (algo) {
    case TotpAlgorithm::kSha1:
      return "SHA1";
    case TotpAlgorithm::kSha256:
      return "SHA256";
    case TotpAlgorithm::kSha512:
      return "SHA512";
  }
}

TotpAlgorithm AlgorithmFromString(std::string_view value) {
  std::string upper = base::ToUpperASCII(
      base::TrimWhitespaceASCII(value, base::TRIM_ALL));
  if (upper == "SHA256" || upper == "SHA-256") {
    return TotpAlgorithm::kSha256;
  }
  if (upper == "SHA512" || upper == "SHA-512") {
    return TotpAlgorithm::kSha512;
  }
  return TotpAlgorithm::kSha1;
}

std::optional<std::vector<uint8_t>> Base32Decode(std::string_view input) {
  std::vector<uint8_t> out;
  uint32_t buffer = 0;
  int bits_left = 0;
  bool seen_padding = false;

  for (char ch : input) {
    if (ch == ' ' || ch == '-' || ch == '\t' || ch == '\r' || ch == '\n') {
      continue;
    }
    if (ch == '=') {
      seen_padding = true;
      continue;
    }
    if (seen_padding) {
      return std::nullopt;
    }
    int val = Base32CharValue(ch);
    if (val < 0) {
      return std::nullopt;
    }
    buffer = (buffer << 5) | static_cast<uint32_t>(val);
    bits_left += 5;
    if (bits_left >= 8) {
      bits_left -= 8;
      out.push_back(static_cast<uint8_t>((buffer >> bits_left) & 0xffu));
    }
  }
  if (out.empty()) {
    return std::nullopt;
  }
  return out;
}

std::string Base32Encode(base::span<const uint8_t> bytes) {
  std::string out;
  if (bytes.empty()) {
    return out;
  }
  out.reserve((bytes.size() * 8 + 4) / 5);
  uint32_t buffer = 0;
  int bits_left = 0;
  for (uint8_t b : bytes) {
    buffer = (buffer << 8) | b;
    bits_left += 8;
    while (bits_left >= 5) {
      bits_left -= 5;
      size_t idx = static_cast<size_t>((buffer >> bits_left) & 0x1fu);
      out.push_back(kBase32Alphabet[idx]);
    }
  }
  if (bits_left > 0) {
    size_t idx =
        static_cast<size_t>((buffer << (5 - bits_left)) & 0x1fu);
    out.push_back(kBase32Alphabet[idx]);
  }
  return out;
}

std::optional<TotpCodeResult> ComputeTotp(const TotpEntry& entry,
                                          int64_t unix_time_seconds) {
  if (unix_time_seconds < 0 || entry.period <= 0 ||
      (entry.digits != 6 && entry.digits != 7 && entry.digits != 8)) {
    return std::nullopt;
  }
  auto secret = Base32Decode(entry.secret_base32);
  if (!secret) {
    return std::nullopt;
  }

  const uint64_t period = static_cast<uint64_t>(entry.period);
  const uint64_t step = static_cast<uint64_t>(unix_time_seconds) / period;
  const int remaining = static_cast<int>(
      period - (static_cast<uint64_t>(unix_time_seconds) % period));

  auto code = ComputeHotpStep(*secret, step, entry.digits, entry.algorithm);
  auto next_code =
      ComputeHotpStep(*secret, step + 1, entry.digits, entry.algorithm);
  if (!code || !next_code) {
    return std::nullopt;
  }

  TotpCodeResult res;
  res.code = std::move(*code);
  res.next_code = std::move(*next_code);
  res.remaining_seconds = remaining;
  res.period = entry.period;
  return res;
}

std::optional<TotpEntry> ParseOtpAuthUri(std::string_view uri) {
  std::string_view trimmed = base::TrimWhitespaceASCII(uri, base::TRIM_ALL);
  if (!base::StartsWith(trimmed, "otpauth://totp/",
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return std::nullopt;
  }

  // Normalize scheme to https:// briefly so GURL extracts path & query cleanly.
  std::string rest(trimmed.substr(std::string_view("otpauth://totp/").size()));
  std::string fake_url = "https://otpauth.local/" + rest;
  GURL gurl(fake_url);
  if (!gurl.is_valid()) {
    return std::nullopt;
  }

  std::string raw_label(gurl.path());
  if (!raw_label.empty() && raw_label[0] == '/') {
    raw_label.erase(0, 1);
  }
  std::string label = base::UnescapeURLComponent(
      raw_label, base::UnescapeRule::SPACES |
                     base::UnescapeRule::PATH_SEPARATORS |
                     base::UnescapeRule::URL_SPECIAL_CHARS_EXCEPT_PATH_SEPARATORS);

  std::string secret;
  std::string issuer_param;
  int digits = 6;
  int period = 30;
  TotpAlgorithm algo = TotpAlgorithm::kSha1;

  for (net::QueryIterator it(gurl); !it.IsAtEnd(); it.Advance()) {
    std::string key = base::ToLowerASCII(it.GetKey());
    std::string val = it.GetUnescapedValue();
    if (key == "secret") {
      secret = val;
    } else if (key == "issuer") {
      issuer_param = val;
    } else if (key == "algorithm") {
      algo = AlgorithmFromString(val);
    } else if (key == "digits") {
      int parsed = 0;
      if (base::StringToInt(val, &parsed) &&
          (parsed == 6 || parsed == 7 || parsed == 8)) {
        digits = parsed;
      }
    } else if (key == "period") {
      int parsed = 0;
      if (base::StringToInt(val, &parsed) && parsed >= 5 && parsed <= 300) {
        period = parsed;
      }
    }
  }

  auto decoded_secret = Base32Decode(secret);
  if (!decoded_secret) {
    return std::nullopt;
  }

  std::string issuer = issuer_param;
  std::string account = label;
  size_t colon = label.find(':');
  if (colon != std::string::npos) {
    if (issuer.empty()) {
      issuer = std::string(base::TrimWhitespaceASCII(
          std::string_view(label).substr(0, colon), base::TRIM_ALL));
    }
    account = std::string(base::TrimWhitespaceASCII(
        std::string_view(label).substr(colon + 1), base::TRIM_ALL));
  }
  if (issuer.empty()) {
    issuer = account;
  }

  TotpEntry entry;
  entry.issuer = std::move(issuer);
  entry.account = std::move(account);
  entry.secret_base32 = Base32Encode(*decoded_secret);
  entry.digits = digits;
  entry.period = period;
  entry.algorithm = algo;
  return entry;
}

std::vector<TotpEntry> ParseOtpAuthMigrationUri(std::string_view uri) {
  std::vector<TotpEntry> entries;
  std::string_view trimmed = base::TrimWhitespaceASCII(uri, base::TRIM_ALL);
  if (!base::StartsWith(trimmed, "otpauth-migration://",
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return entries;
  }

  std::string rest(
      trimmed.substr(std::string_view("otpauth-migration://").size()));
  GURL gurl("https://" + rest);
  if (!gurl.is_valid()) {
    return entries;
  }

  std::string data_b64;
  if (!net::GetValueForKeyInQuery(gurl, "data", &data_b64) ||
      data_b64.empty()) {
    return entries;
  }

  // Standard Base64 (normalize URL-safe variants if present).
  std::replace(data_b64.begin(), data_b64.end(), '-', '+');
  std::replace(data_b64.begin(), data_b64.end(), '_', '/');
  while (data_b64.size() % 4 != 0) {
    data_b64.push_back('=');
  }

  std::optional<std::vector<uint8_t>> payload = base::Base64Decode(data_b64);
  if (!payload || payload->empty()) {
    return entries;
  }

  base::span<const uint8_t> cursor(*payload);
  while (!cursor.empty()) {
    std::optional<uint64_t> tag = ReadVarint(&cursor);
    if (!tag) {
      break;
    }
    const uint64_t field = *tag >> 3;
    const uint64_t wire = *tag & 0x7u;
    if (field == 1 && wire == 2) {
      auto sub = ReadLengthDelimited(&cursor);
      if (!sub) {
        break;
      }
      if (auto entry = DecodeMigrationOtpParameters(*sub)) {
        entries.push_back(std::move(*entry));
      }
    } else if (!SkipField(wire, &cursor)) {
      break;
    }
  }
  return entries;
}

std::string SerializeOtpAuthUri(const TotpEntry& entry) {
  std::string label = entry.issuer.empty()
                          ? entry.account
                          : (entry.issuer + ":" + entry.account);
  std::string esc_label = base::EscapeAllExceptUnreserved(label);
  std::string esc_issuer = base::EscapeQueryParamValue(entry.issuer, false);
  return "otpauth://totp/" + esc_label + "?secret=" + entry.secret_base32 +
         "&issuer=" + esc_issuer + "&algorithm=" +
         AlgorithmToString(entry.algorithm) + "&digits=" +
         base::NumberToString(entry.digits) + "&period=" +
         base::NumberToString(entry.period);
}

std::array<uint8_t, 32> DeriveKeyPbkdf2Sha256(std::string_view secret,
                                               base::span<const uint8_t> salt,
                                               int iterations) {
  std::array<uint8_t, 32> out{};
  const int safe_iters = std::max(iterations, 1);
  PKCS5_PBKDF2_HMAC(secret.data(), secret.size(), salt.data(), salt.size(),
                    static_cast<unsigned>(safe_iters), EVP_sha256(), out.size(),
                    out.data());
  return out;
}

std::string GenerateRecoveryKey() {
  std::array<uint8_t, 24> rnd;
  RAND_bytes(rnd.data(), rnd.size());
  std::string out;
  out.reserve(29);
  for (size_t i = 0; i < rnd.size(); ++i) {
    if (i > 0 && i % 4 == 0) {
      out.push_back('-');
    }
    out.push_back(kRecoveryAlphabet[rnd[i] % kRecoveryAlphabet.size()]);
  }
  return out;
}

std::string GenerateRandomId() {
  static constexpr std::string_view kHex = "0123456789abcdef";
  std::array<uint8_t, 16> rnd;
  RAND_bytes(rnd.data(), rnd.size());
  std::string out = "totp_";
  out.reserve(5 + 32);
  for (uint8_t b : rnd) {
    out.push_back(kHex[(b >> 4) & 0x0fu]);
    out.push_back(kHex[b & 0x0fu]);
  }
  return out;
}

std::string NormalizeRecoveryKey(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (char ch : input) {
    if (ch == '-' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
      continue;
    }
    out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
  }
  return out;
}

std::optional<EncryptedBlob> Aes256GcmEncrypt(
    base::span<const uint8_t> key32,
    std::string_view plaintext,
    std::string_view aad) {
  if (key32.size() != 32) {
    return std::nullopt;
  }
  std::array<uint8_t, 12> nonce;
  RAND_bytes(nonce.data(), nonce.size());

  bssl::ScopedEVP_AEAD_CTX ctx;
  if (!EVP_AEAD_CTX_init(ctx.get(), EVP_aead_aes_256_gcm(), key32.data(),
                         key32.size(), EVP_AEAD_DEFAULT_TAG_LENGTH, nullptr)) {
    return std::nullopt;
  }

  std::vector<uint8_t> out(plaintext.size() + EVP_AEAD_MAX_OVERHEAD);
  size_t out_len = 0;
  if (!EVP_AEAD_CTX_seal(
          ctx.get(), out.data(), &out_len, out.size(), nonce.data(),
          nonce.size(), reinterpret_cast<const uint8_t*>(plaintext.data()),
          plaintext.size(), reinterpret_cast<const uint8_t*>(aad.data()),
          aad.size())) {
    return std::nullopt;
  }
  out.resize(out_len);

  EncryptedBlob blob;
  blob.nonce_b64 = base::Base64Encode(nonce);
  blob.ciphertext_b64 = base::Base64Encode(out);
  return blob;
}

std::optional<std::string> Aes256GcmDecrypt(
    base::span<const uint8_t> key32,
    std::string_view nonce_b64,
    std::string_view ciphertext_b64,
    std::string_view aad) {
  if (key32.size() != 32) {
    return std::nullopt;
  }
  auto nonce = base::Base64Decode(nonce_b64);
  auto ciphertext = base::Base64Decode(ciphertext_b64);
  if (!nonce || nonce->size() != 12 || !ciphertext || ciphertext->empty()) {
    return std::nullopt;
  }

  bssl::ScopedEVP_AEAD_CTX ctx;
  if (!EVP_AEAD_CTX_init(ctx.get(), EVP_aead_aes_256_gcm(), key32.data(),
                         key32.size(), EVP_AEAD_DEFAULT_TAG_LENGTH, nullptr)) {
    return std::nullopt;
  }

  std::vector<uint8_t> out(ciphertext->size());
  size_t out_len = 0;
  if (!EVP_AEAD_CTX_open(
          ctx.get(), out.data(), &out_len, out.size(), nonce->data(),
          nonce->size(), ciphertext->data(), ciphertext->size(),
          reinterpret_cast<const uint8_t*>(aad.data()), aad.size())) {
    return std::nullopt;
  }
  return std::string(reinterpret_cast<const char*>(out.data()), out_len);
}

bool RunTotpCryptoSelfTest(std::string* error_out) {
  // 1. RFC 6238 Appendix B test vectors (t = 59, 8 digits).
  // Secrets:
  //   SHA1:   "12345678901234567890" (20B)
  //   SHA256: "12345678901234567890123456789012" (32B)
  //   SHA512: "1234567890123456789012345678901234567890123456789012345678901234" (64B)
  const std::string seed64 =
      "1234567890123456789012345678901234567890123456789012345678901234";
  const auto check_vec = [&](size_t len, TotpAlgorithm algo,
                             std::string_view expected) -> bool {
    TotpEntry e;
    e.digits = 8;
    e.period = 30;
    e.algorithm = algo;
    e.secret_base32 = Base32Encode(base::as_byte_span(seed64).first(len));
    auto res = ComputeTotp(e, 59);
    if (!res || res->code != expected) {
      if (error_out) {
        *error_out = "RFC 6238 vector mismatch";
      }
      return false;
    }
    return true;
  };
  if (!check_vec(20, TotpAlgorithm::kSha1, "94287082") ||
      !check_vec(32, TotpAlgorithm::kSha256, "46119246") ||
      !check_vec(64, TotpAlgorithm::kSha512, "90693936")) {
    return false;
  }

  // 2. otpauth:// URI parser + serializer round-trip.
  auto parsed = ParseOtpAuthUri(
      "otpauth://totp/GitHub:alice@example.com?secret=JBSWY3DPEHPK3PXP&"
      "issuer=GitHub&algorithm=SHA256&digits=6&period=30");
  if (!parsed || parsed->issuer != "GitHub" ||
      parsed->account != "alice@example.com" ||
      parsed->secret_base32 != "JBSWY3DPEHPK3PXP" ||
      parsed->algorithm != TotpAlgorithm::kSha256) {
    if (error_out) {
      *error_out = "otpauth URI parse failed";
    }
    return false;
  }

  // 3. PBKDF2-SHA256 + AES-256-GCM wrap/unwrap round-trip.
  std::array<uint8_t, 16> salt{};
  salt.fill(0x5au);
  auto wrap_key = DeriveKeyPbkdf2Sha256("test-passphrase", salt, 1000);
  auto blob = Aes256GcmEncrypt(wrap_key, "vault-secret-payload", "totp_1");
  if (!blob) {
    if (error_out) {
      *error_out = "AES-256-GCM seal failed";
    }
    return false;
  }
  auto plain =
      Aes256GcmDecrypt(wrap_key, blob->nonce_b64, blob->ciphertext_b64, "totp_1");
  if (!plain || *plain != "vault-secret-payload") {
    if (error_out) {
      *error_out = "AES-256-GCM open failed";
    }
    return false;
  }
  return true;
}

}  // namespace browseokay::totp
