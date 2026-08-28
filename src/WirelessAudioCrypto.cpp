// SPDX-License-Identifier: MIT

#include "WirelessAudioCrypto.h"

#if defined(CODEX_STOPWATCH_WIFI_MIC)

#include <cstring>
#include <mbedtls/gcm.h>

namespace wireless_audio {
namespace {

bool initialize(mbedtls_gcm_context& context, const Key& key) {
  mbedtls_gcm_init(&context);
  return mbedtls_gcm_setkey(&context, MBEDTLS_CIPHER_ID_AES, key.data(),
                            kKeyBytes * 8) == 0;
}

std::array<std::uint8_t, kNonceBytes> nonceFromHeader(const Header& header) {
  std::array<std::uint8_t, kNonceBytes> nonce{};
  std::memcpy(nonce.data(), header.session_id_be,
              sizeof(header.session_id_be));
  std::memcpy(nonce.data() + sizeof(header.session_id_be),
              header.sequence_be, sizeof(header.sequence_be));
  return nonce;
}

}  // namespace

bool seal(const Key& key, const Header& header, const std::uint8_t* plaintext,
          std::size_t plaintextBytes, SealedPacket& sealed) {
  sealed.size = 0;
  if ((plaintext == nullptr && plaintextBytes != 0) ||
      plaintextBytes > kAudioPayloadBytes ||
      !validateHeader(header, plaintextBytes)) {
    return false;
  }

  std::memcpy(sealed.bytes.data(), &header, sizeof(header));
  const auto nonce = nonceFromHeader(header);
  mbedtls_gcm_context context;
  if (!initialize(context, key)) {
    mbedtls_gcm_free(&context);
    return false;
  }
  const std::uint8_t emptyPlaintext = 0;
  const std::uint8_t* gcmPlaintext =
      plaintextBytes == 0 ? &emptyPlaintext : plaintext;
  const int result = mbedtls_gcm_crypt_and_tag(
      &context, MBEDTLS_GCM_ENCRYPT, plaintextBytes, nonce.data(), nonce.size(),
      reinterpret_cast<const std::uint8_t*>(&header), sizeof(header), gcmPlaintext,
      sealed.bytes.data() + kHeaderBytes, kTagBytes,
      sealed.bytes.data() + kHeaderBytes + plaintextBytes);
  mbedtls_gcm_free(&context);
  if (result != 0) return false;
  sealed.size = kHeaderBytes + plaintextBytes + kTagBytes;
  return true;
}

OpenResult open(const Key& key, const std::uint8_t* datagram,
                std::size_t datagramBytes, std::uint8_t* plaintext,
                std::size_t plaintextCapacity, std::size_t& plaintextBytes) {
  plaintextBytes = 0;
  if (datagram == nullptr || plaintext == nullptr) {
    return OpenResult::InvalidArgument;
  }
  if (datagramBytes < kHeaderBytes + kTagBytes ||
      datagramBytes > kMaximumDatagramBytes) {
    return OpenResult::MalformedHeader;
  }

  Header header;
  std::memcpy(&header, datagram, sizeof(header));
  const std::size_t ciphertextBytes = datagramBytes - kHeaderBytes - kTagBytes;
  if (!validateHeader(header, ciphertextBytes)) {
    return OpenResult::MalformedHeader;
  }
  if (plaintextCapacity < ciphertextBytes) {
    return OpenResult::OutputTooSmall;
  }

  const auto nonce = nonceFromHeader(header);
  mbedtls_gcm_context context;
  if (!initialize(context, key)) {
    mbedtls_gcm_free(&context);
    return OpenResult::CryptoFailure;
  }
  const int result = mbedtls_gcm_auth_decrypt(
      &context, ciphertextBytes, nonce.data(), nonce.size(), datagram,
      kHeaderBytes, datagram + kHeaderBytes + ciphertextBytes, kTagBytes,
      datagram + kHeaderBytes, plaintext);
  mbedtls_gcm_free(&context);
  if (result == MBEDTLS_ERR_GCM_AUTH_FAILED) {
    return OpenResult::AuthenticationFailed;
  }
  if (result != 0) return OpenResult::CryptoFailure;
  plaintextBytes = ciphertextBytes;
  return OpenResult::Opened;
}

}  // namespace wireless_audio

#endif  // CODEX_STOPWATCH_WIFI_MIC
