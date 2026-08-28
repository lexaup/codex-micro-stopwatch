// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>

#include "WirelessUndoProtocol.h"

namespace undo_window {

enum class State : std::uint8_t {
  Inactive,
  WaitingEligibility,
  Eligible,
  Requested,
  Succeeded,
  Failed,
};

struct Request {
  std::uint32_t generation{0};
  std::uint32_t nonce{0};
};

enum class ApplyResult : std::uint8_t {
  Ignored,
  Success,
  Rejected,
  Failed,
};

class Window {
 public:
  static constexpr std::uint32_t kEligibilityTimeoutMs = 60000;
  static constexpr std::uint32_t kRequestTimeoutMs = 1500;

  void beginVoice(std::uint32_t generation) {
    generation_ = generation;
    requestNonce_ = 0;
    state_ = State::Inactive;
    stateStartedAtMs_ = 0;
  }

  void finishVoice(std::uint32_t generation) {
    if (generation == generation_ && state_ == State::Inactive) {
      state_ = State::WaitingEligibility;
    }
  }

  bool markEligible(std::uint32_t generation, std::uint32_t nowMs) {
    if (generation != generation_ ||
        state_ != State::WaitingEligibility) {
      return false;
    }
    state_ = State::Eligible;
    stateStartedAtMs_ = nowMs;
    return true;
  }

  bool request(std::uint32_t nowMs, std::uint32_t nonce, Request& output) {
    if (state_ != State::Eligible || nonce == 0) {
      return false;
    }
    if (elapsed(nowMs, stateStartedAtMs_) >= kEligibilityTimeoutMs) {
      state_ = State::Failed;
      requestNonce_ = 0;
      return false;
    }
    requestNonce_ = nonce;
    stateStartedAtMs_ = nowMs;
    state_ = State::Requested;
    output = {generation_, requestNonce_};
    return true;
  }

  ApplyResult applyResult(std::uint32_t generation, std::uint32_t nonce,
                          wireless_undo::ResultCode code) {
    if (state_ != State::Requested || generation != generation_ ||
        nonce != requestNonce_) {
      return ApplyResult::Ignored;
    }

    requestNonce_ = 0;
    if (code == wireless_undo::ResultCode::Success) {
      state_ = State::Succeeded;
      return ApplyResult::Success;
    }
    state_ = State::Failed;
    return code == wireless_undo::ResultCode::Rejected
               ? ApplyResult::Rejected
               : ApplyResult::Failed;
  }

  bool invalidate(wireless_undo::InvalidationReason) {
    if (state_ != State::WaitingEligibility && state_ != State::Eligible &&
        state_ != State::Requested) {
      return false;
    }
    state_ = State::Inactive;
    requestNonce_ = 0;
    stateStartedAtMs_ = 0;
    return true;
  }

  bool update(std::uint32_t nowMs) {
    const bool eligibilityExpired =
        state_ == State::Eligible &&
        elapsed(nowMs, stateStartedAtMs_) >= kEligibilityTimeoutMs;
    const bool requestExpired =
        state_ == State::Requested &&
        elapsed(nowMs, stateStartedAtMs_) >= kRequestTimeoutMs;
    if (!eligibilityExpired && !requestExpired) {
      return false;
    }
    state_ = State::Failed;
    requestNonce_ = 0;
    return true;
  }

  bool eligible() const { return state_ == State::Eligible; }
  State state() const { return state_; }
  std::uint32_t generation() const { return generation_; }

 private:
  static std::uint32_t elapsed(std::uint32_t now, std::uint32_t then) {
    return now - then;
  }

  State state_{State::Inactive};
  std::uint32_t generation_{0};
  std::uint32_t requestNonce_{0};
  std::uint32_t stateStartedAtMs_{0};
};

}  // namespace undo_window
