// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <cstdint>

#include "WirelessAudioProtocol.h"

namespace wireless_undo {

enum class ResultCode : std::uint8_t {
  Success = 1,
  Rejected = 2,
  Failed = 3,
};

enum class InvalidationReason : std::uint8_t {
  NewVoice = 1,
  Send = 2,
  Sleep = 3,
  Reconnect = 4,
  Timeout = 5,
  HostStateChanged = 6,
};

enum class ChannelState : std::uint8_t {
  Other,
  Starting,
  Ready,
  Live,
};

struct Control {
  wireless_audio::PacketType type{wireless_audio::PacketType::Error};
  std::uint32_t generation{0};
  std::uint32_t requestNonce{0};
  std::uint8_t code{0};

  static constexpr Control eligible(std::uint32_t generation) {
    return {wireless_audio::PacketType::UndoEligible, generation, 0, 0};
  }

  static constexpr Control request(std::uint32_t generation,
                                   std::uint32_t nonce) {
    return {wireless_audio::PacketType::UndoRequest, generation, nonce, 0};
  }

  static constexpr Control result(std::uint32_t generation,
                                  std::uint32_t nonce,
                                  ResultCode resultCode) {
    return {wireless_audio::PacketType::UndoResult, generation, nonce,
            static_cast<std::uint8_t>(resultCode)};
  }

  static constexpr Control invalidated(std::uint32_t generation,
                                       InvalidationReason reason) {
    return {wireless_audio::PacketType::InputInvalidated, generation, 0,
            static_cast<std::uint8_t>(reason)};
  }
};

constexpr bool isKnownResultCode(std::uint8_t code) {
  return code >= static_cast<std::uint8_t>(ResultCode::Success) &&
         code <= static_cast<std::uint8_t>(ResultCode::Failed);
}

constexpr bool isKnownInvalidationReason(std::uint8_t code) {
  return code >= static_cast<std::uint8_t>(InvalidationReason::NewVoice) &&
         code <= static_cast<std::uint8_t>(
                     InvalidationReason::HostStateChanged);
}

inline void writeUInt32(std::uint8_t* destination, std::uint32_t value) {
  destination[0] = static_cast<std::uint8_t>(value >> 24);
  destination[1] = static_cast<std::uint8_t>(value >> 16);
  destination[2] = static_cast<std::uint8_t>(value >> 8);
  destination[3] = static_cast<std::uint8_t>(value);
}

inline std::uint32_t readUInt32(const std::uint8_t* source) {
  return (static_cast<std::uint32_t>(source[0]) << 24) |
         (static_cast<std::uint32_t>(source[1]) << 16) |
         (static_cast<std::uint32_t>(source[2]) << 8) |
         static_cast<std::uint32_t>(source[3]);
}

inline bool encodeGeneration(std::uint32_t generation,
                             std::uint8_t (&output)[4]) {
  writeUInt32(output, generation);
  return true;
}

inline bool decodeGeneration(const std::uint8_t* payload, std::size_t length,
                             std::uint32_t& generation) {
  if (payload == nullptr || length != 4) {
    return false;
  }
  generation = readUInt32(payload);
  return true;
}

constexpr bool isInboundControl(wireless_audio::PacketType type) {
  return type == wireless_audio::PacketType::UndoEligible ||
         type == wireless_audio::PacketType::UndoResult ||
         type == wireless_audio::PacketType::InputInvalidated;
}

constexpr bool acceptsInboundControl(wireless_audio::PacketType type,
                                     ChannelState state) {
  return isInboundControl(type) &&
         (state == ChannelState::Ready || state == ChannelState::Live);
}

inline std::size_t encodedLength(wireless_audio::PacketType type) {
  switch (type) {
    case wireless_audio::PacketType::UndoEligible:
      return 4;
    case wireless_audio::PacketType::UndoRequest:
      return 8;
    case wireless_audio::PacketType::UndoResult:
      return 9;
    case wireless_audio::PacketType::InputInvalidated:
      return 5;
    default:
      return 0;
  }
}

inline bool encode(const Control& control, std::uint8_t* output,
                   std::size_t capacity, std::size_t& length) {
  length = encodedLength(control.type);
  if (output == nullptr || length == 0 || capacity < length) {
    length = 0;
    return false;
  }
  if (control.type == wireless_audio::PacketType::UndoResult &&
      !isKnownResultCode(control.code)) {
    length = 0;
    return false;
  }
  if (control.type == wireless_audio::PacketType::InputInvalidated &&
      !isKnownInvalidationReason(control.code)) {
    length = 0;
    return false;
  }

  writeUInt32(output, control.generation);
  if (control.type == wireless_audio::PacketType::UndoRequest ||
      control.type == wireless_audio::PacketType::UndoResult) {
    writeUInt32(output + 4, control.requestNonce);
  }
  if (control.type == wireless_audio::PacketType::UndoResult) {
    output[8] = control.code;
  } else if (control.type == wireless_audio::PacketType::InputInvalidated) {
    output[4] = control.code;
  }
  return true;
}

inline bool decode(wireless_audio::PacketType type,
                   const std::uint8_t* payload, std::size_t length,
                   Control& output) {
  const std::size_t expectedLength = encodedLength(type);
  if (payload == nullptr || expectedLength == 0 || length != expectedLength) {
    return false;
  }

  Control decoded{type, readUInt32(payload), 0, 0};
  if (type == wireless_audio::PacketType::UndoRequest ||
      type == wireless_audio::PacketType::UndoResult) {
    decoded.requestNonce = readUInt32(payload + 4);
  }
  if (type == wireless_audio::PacketType::UndoResult) {
    if (!isKnownResultCode(payload[8])) {
      return false;
    }
    decoded.code = payload[8];
  } else if (type == wireless_audio::PacketType::InputInvalidated) {
    if (!isKnownInvalidationReason(payload[4])) {
      return false;
    }
    decoded.code = payload[4];
  }
  output = decoded;
  return true;
}

}  // namespace wireless_undo
