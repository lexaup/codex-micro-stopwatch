// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>

namespace wireless_audio_handoff {

constexpr uint32_t kSpeakerDmaDrainMs = 48;

enum class State {
  MicrophoneReady,
  ChimeStarting,
  ChimePlaying,
  ChimeDraining,
  MicrophoneRestoring,
  Failed,
};

enum class Action {
  None,
  PauseMicrophoneAndStartChime,
  StopSpeakerAndResumeMicrophone,
};

class Coordinator {
 public:
  State state() const { return state_; }

  Action requestChime(bool microphoneSessionActive) {
    if (microphoneSessionActive || state_ != State::MicrophoneReady) {
      return Action::None;
    }
    state_ = State::ChimeStarting;
    return Action::PauseMicrophoneAndStartChime;
  }

  Action chimeStarted(bool success) {
    if (state_ != State::ChimeStarting) return Action::None;
    if (success) {
      state_ = State::ChimePlaying;
      return Action::None;
    }
    state_ = State::MicrophoneRestoring;
    return Action::StopSpeakerAndResumeMicrophone;
  }

  Action poll(bool speakerPlaying, uint32_t nowMs) {
    if (state_ == State::ChimePlaying) {
      if (speakerPlaying) return Action::None;
      state_ = State::ChimeDraining;
      drainStartedAtMs_ = nowMs;
      return Action::None;
    }
    if (state_ != State::ChimeDraining) {
      return Action::None;
    }
    if (speakerPlaying) {
      state_ = State::ChimePlaying;
      return Action::None;
    }
    if (static_cast<uint32_t>(nowMs - drainStartedAtMs_) <
        kSpeakerDmaDrainMs) {
      return Action::None;
    }
    state_ = State::MicrophoneRestoring;
    return Action::StopSpeakerAndResumeMicrophone;
  }

  Action requestMicrophone() {
    if (state_ == State::MicrophoneReady) return Action::None;
    if (state_ == State::ChimeStarting || state_ == State::ChimePlaying ||
        state_ == State::ChimeDraining || state_ == State::Failed) {
      state_ = State::MicrophoneRestoring;
      return Action::StopSpeakerAndResumeMicrophone;
    }
    return Action::None;
  }

  void microphoneRestored(bool success) {
    if (state_ != State::MicrophoneRestoring) return;
    state_ = success ? State::MicrophoneReady : State::Failed;
  }

 private:
  State state_ = State::MicrophoneReady;
  uint32_t drainStartedAtMs_ = 0;
};

}  // namespace wireless_audio_handoff
