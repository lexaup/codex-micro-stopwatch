// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "WirelessAudioProtocol.h"

namespace wireless_audio {

constexpr std::size_t kKeyBytes = 32;
constexpr std::size_t kTagBytes = 16;
constexpr std::size_t kMaximumDatagramBytes =
    kHeaderBytes + kAudioPayloadBytes + kTagBytes;

using Key = std::array<std::uint8_t, kKeyBytes>;

struct SealedPacket {
  std::array<std::uint8_t, kMaximumDatagramBytes> bytes{};
  std::size_t size = 0;
};

enum class OpenResult : std::uint8_t {
  Opened,
  InvalidArgument,
  MalformedHeader,
  OutputTooSmall,
  AuthenticationFailed,
  CryptoFailure,
};

bool seal(const Key& key, const Header& header, const std::uint8_t* plaintext,
          std::size_t plaintextBytes, SealedPacket& sealed);

OpenResult open(const Key& key, const std::uint8_t* datagram,
                std::size_t datagramBytes, std::uint8_t* plaintext,
                std::size_t plaintextCapacity, std::size_t& plaintextBytes);

}  // namespace wireless_audio
