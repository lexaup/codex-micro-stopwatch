// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

#include "WirelessMicCapture.h"
#include "WirelessProvisioning.h"
#include "WirelessUndoProtocol.h"

namespace wireless_audio_transport {

enum class State : std::uint8_t {
  Unprovisioned,
  Connecting,
  Discovering,
  Ready,
  Starting,
  Live,
  Offline,
};
struct Stats { std::uint64_t sentBlocks = 0; std::uint64_t sendFailures = 0; std::uint64_t authFailures = 0; State state = State::Unprovisioned; };

enum class ControlEventType : std::uint8_t {
  UndoEligible,
  UndoResult,
  InputInvalidated,
  TransportReset,
};

struct ControlEvent {
  ControlEventType type{ControlEventType::TransportReset};
  std::uint32_t generation{0};
  std::uint32_t nonce{0};
  std::uint8_t code{0};
};

bool begin(const wireless_provisioning::Config& config);
bool startStream(std::uint32_t generation);
bool sendBlock(const stopwatch_wireless_mic::CaptureBlock& block);
void finishStream(std::uint32_t generation);
void pollControl();
bool popControlEvent(ControlEvent& output);
bool sendUndoRequest(std::uint32_t generation, std::uint32_t nonce);
bool sendInvalidation(std::uint32_t generation,
                      wireless_undo::InvalidationReason reason);
std::uint32_t epoch();
bool hostReady();
State state();
Stats snapshotStats();

}  // namespace wireless_audio_transport
