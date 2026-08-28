// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace wireless_audio {

constexpr std::uint8_t kVersion = 1;
constexpr std::size_t kHeaderBytes = 32;
constexpr std::size_t kNonceBytes = 12;
constexpr std::uint16_t kAudioPayloadBytes = 960;

enum class PacketType : std::uint8_t {
  Start = 1,
  Audio = 2,
  Stop = 3,
  Ready = 4,
  Keepalive = 5,
  Error = 6,
  UndoEligible = 7,
  UndoRequest = 8,
  UndoResult = 9,
  InputInvalidated = 10,
};

#pragma pack(push, 1)
struct Header {
  std::uint8_t magic[4];
  std::uint8_t version;
  std::uint8_t type;
  std::uint8_t flags_be[2];
  std::uint8_t session_id_be[8];
  std::uint8_t sequence_be[4];
  std::uint8_t sample_counter_be[8];
  std::uint8_t payload_length_be[2];
  std::uint8_t reserved_be[2];
};
#pragma pack(pop)

static_assert(sizeof(Header) == kHeaderBytes,
              "wireless audio header layout changed");

template <std::size_t Size>
constexpr void writeBigEndian(std::uint8_t (&destination)[Size],
                              std::uint64_t value) {
  for (std::size_t index = 0; index < Size; ++index) {
    const std::size_t shift = (Size - index - 1) * 8;
    destination[index] = static_cast<std::uint8_t>(value >> shift);
  }
}

template <std::size_t Size>
constexpr std::uint64_t readBigEndian(const std::uint8_t (&source)[Size]) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < Size; ++index) {
    value = (value << 8) | source[index];
  }
  return value;
}

constexpr bool isKnownPacketType(std::uint8_t rawType) {
  return rawType >= static_cast<std::uint8_t>(PacketType::Start) &&
         rawType <= static_cast<std::uint8_t>(PacketType::InputInvalidated);
}

constexpr Header makeHeader(PacketType type, std::uint64_t sessionId,
                            std::uint32_t sequence,
                            std::uint64_t sampleCounter,
                            std::uint16_t payloadLength,
                            std::uint16_t flags = 0) {
  Header header{{0x43, 0x31, 0x35, 0x32}, kVersion,
                static_cast<std::uint8_t>(type), {}, {}, {}, {}, {}, {}};
  writeBigEndian(header.flags_be, flags);
  writeBigEndian(header.session_id_be, sessionId);
  writeBigEndian(header.sequence_be, sequence);
  writeBigEndian(header.sample_counter_be, sampleCounter);
  writeBigEndian(header.payload_length_be, payloadLength);
  return header;
}

constexpr bool validateHeader(const Header& header,
                              std::size_t availablePayloadBytes) {
  return header.magic[0] == 0x43 && header.magic[1] == 0x31 &&
         header.magic[2] == 0x35 && header.magic[3] == 0x32 &&
         header.version == kVersion && isKnownPacketType(header.type) &&
         header.reserved_be[0] == 0 && header.reserved_be[1] == 0 &&
         readBigEndian(header.payload_length_be) == availablePayloadBytes;
}

constexpr std::array<std::uint8_t, kNonceBytes> makeNonce(
    std::uint64_t sessionId, std::uint32_t sequence) {
  std::array<std::uint8_t, kNonceBytes> nonce{};
  for (std::size_t index = 0; index < 8; ++index) {
    nonce[index] = static_cast<std::uint8_t>(
        sessionId >> ((7 - index) * 8));
  }
  for (std::size_t index = 0; index < 4; ++index) {
    nonce[index + 8] = static_cast<std::uint8_t>(
        sequence >> ((3 - index) * 8));
  }
  return nonce;
}

}  // namespace wireless_audio
