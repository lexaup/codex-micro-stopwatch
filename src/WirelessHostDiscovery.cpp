// SPDX-License-Identifier: MIT

#include "WirelessHostDiscovery.h"

#include <algorithm>
#include <array>
#include <cstring>

#if defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#else
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
#endif

namespace wireless_host_discovery {
namespace {

constexpr char kDiscoveryLabel[] = "c152-audio-discovery-id-v1";

int nibble(char value) {
  if (value >= '0' && value <= '9') return value - '0';
  if (value >= 'a' && value <= 'f') return value - 'a' + 10;
  if (value >= 'A' && value <= 'F') return value - 'A' + 10;
  return -1;
}

#if defined(__APPLE__)
void hmacSha256(const std::uint8_t* key, std::size_t keyBytes,
                const std::uint8_t* data, std::size_t dataBytes,
                std::uint8_t* output) {
  CCHmac(kCCHmacAlgSHA256, key, keyBytes, data, dataBytes, output);
}
#endif

}  // namespace

bool deriveBindingTag(const wireless_audio::Key& key, BindingTag& output) {
#if defined(__APPLE__)
  std::array<std::uint8_t, CC_SHA256_DIGEST_LENGTH> salt{};
  std::array<std::uint8_t, CC_SHA256_DIGEST_LENGTH> pseudoRandomKey{};
  hmacSha256(salt.data(), salt.size(), key.data(), key.size(),
             pseudoRandomKey.data());
  std::array<std::uint8_t, sizeof(kDiscoveryLabel)> info{};
  std::memcpy(info.data(), kDiscoveryLabel, sizeof(kDiscoveryLabel) - 1);
  info.back() = 1;
  std::array<std::uint8_t, CC_SHA256_DIGEST_LENGTH> expanded{};
  hmacSha256(pseudoRandomKey.data(), pseudoRandomKey.size(), info.data(),
             info.size(), expanded.data());
  std::copy_n(expanded.begin(), output.size(), output.begin());
  return true;
#else
  const mbedtls_md_info_t* info =
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return info != nullptr &&
         mbedtls_hkdf(info, nullptr, 0, key.data(), key.size(),
                      reinterpret_cast<const unsigned char*>(kDiscoveryLabel),
                      sizeof(kDiscoveryLabel) - 1, output.data(),
                      output.size()) == 0;
#endif
}

std::string hex(const BindingTag& tag) {
  constexpr char digits[] = "0123456789abcdef";
  std::string result(tag.size() * 2, '0');
  for (std::size_t index = 0; index < tag.size(); ++index) {
    result[index * 2] = digits[tag[index] >> 4];
    result[index * 2 + 1] = digits[tag[index] & 0x0f];
  }
  return result;
}

bool parseHex(const std::string& text, BindingTag& output) {
  if (text.size() != output.size() * 2) return false;
  BindingTag parsed{};
  for (std::size_t index = 0; index < parsed.size(); ++index) {
    const int high = nibble(text[index * 2]);
    const int low = nibble(text[index * 2 + 1]);
    if (high < 0 || low < 0) return false;
    parsed[index] = static_cast<std::uint8_t>((high << 4) | low);
  }
  output = parsed;
  return true;
}

}  // namespace wireless_host_discovery
