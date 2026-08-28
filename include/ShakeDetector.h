// SPDX-License-Identifier: MIT

#pragma once

#include <cmath>
#include <cstdint>

namespace shake_detector {

struct Sample {
  std::uint32_t atMs;
  float xG;
  float yG;
  float zG;
};

class Detector {
 public:
  static constexpr float kGravityAlpha = 0.10f;
  static constexpr float kImpulseThresholdG = 1.15f;
  static constexpr float kReleaseThresholdG = 0.35f;
  static constexpr std::uint32_t kOppositeWindowMs = 350;
  static constexpr std::uint32_t kCooldownMs = 1500;

  bool update(const Sample& sample) {
    if (!initialized_) {
      gravity_[0] = sample.xG;
      gravity_[1] = sample.yG;
      gravity_[2] = sample.zG;
      initialized_ = true;
      return false;
    }

    const float raw[3]{sample.xG, sample.yG, sample.zG};
    float linear[3]{};
    for (int axis = 0; axis < 3; ++axis) {
      linear[axis] = raw[axis] - gravity_[axis];
    }

    if (phase_ == Phase::Cooldown) {
      updateGravity(raw);
      if (elapsed(sample.atMs, cooldownStartedAtMs_) >= kCooldownMs) {
        phase_ = Phase::Idle;
        candidateCount_ = 0;
      }
      return false;
    }

    if (phase_ != Phase::Idle &&
        elapsed(sample.atMs, firstImpulseAtMs_) > kOppositeWindowMs) {
      resetGesture();
    }

    if (phase_ == Phase::Idle) {
      const int axis = dominantAxis(linear);
      const float value = linear[axis];
      if (std::fabs(value) >= kImpulseThresholdG) {
        const int sign = value >= 0.0f ? 1 : -1;
        if (candidateCount_ > 0 && candidateAxis_ == axis &&
            candidateSign_ == sign) {
          ++candidateCount_;
        } else {
          candidateAxis_ = axis;
          candidateSign_ = sign;
          candidateCount_ = 1;
          firstImpulseAtMs_ = sample.atMs;
        }
        if (candidateCount_ >= 2) {
          activeAxis_ = candidateAxis_;
          firstSign_ = candidateSign_;
          phase_ = Phase::FirstImpulse;
          oppositeCount_ = 0;
        }
      } else {
        candidateCount_ = 0;
        updateGravity(raw);
      }
      return false;
    }

    const float activeValue = linear[activeAxis_];
    if (phase_ == Phase::FirstImpulse) {
      if (std::fabs(activeValue) <= kReleaseThresholdG) {
        phase_ = Phase::Released;
      }
      return false;
    }

    if (phase_ == Phase::Released) {
      const bool isOpposite =
          std::fabs(activeValue) >= kImpulseThresholdG &&
          ((activeValue >= 0.0f ? 1 : -1) == -firstSign_);
      if (isOpposite) {
        ++oppositeCount_;
        if (oppositeCount_ >= 2) {
          phase_ = Phase::Cooldown;
          cooldownStartedAtMs_ = sample.atMs;
          return true;
        }
      } else {
        oppositeCount_ = 0;
      }
    }
    return false;
  }

  void reset() {
    initialized_ = false;
    gravity_[0] = gravity_[1] = gravity_[2] = 0.0f;
    phase_ = Phase::Idle;
    resetGesture();
    cooldownStartedAtMs_ = 0;
  }

 private:
  enum class Phase : std::uint8_t {
    Idle,
    FirstImpulse,
    Released,
    Cooldown,
  };

  static std::uint32_t elapsed(std::uint32_t now, std::uint32_t then) {
    return now - then;
  }

  static int dominantAxis(const float (&values)[3]) {
    int axis = 0;
    if (std::fabs(values[1]) > std::fabs(values[axis])) {
      axis = 1;
    }
    if (std::fabs(values[2]) > std::fabs(values[axis])) {
      axis = 2;
    }
    return axis;
  }

  void updateGravity(const float (&raw)[3]) {
    for (int axis = 0; axis < 3; ++axis) {
      gravity_[axis] += kGravityAlpha * (raw[axis] - gravity_[axis]);
    }
  }

  void resetGesture() {
    phase_ = Phase::Idle;
    candidateAxis_ = 0;
    candidateSign_ = 0;
    candidateCount_ = 0;
    activeAxis_ = 0;
    firstSign_ = 0;
    oppositeCount_ = 0;
    firstImpulseAtMs_ = 0;
  }

  bool initialized_{false};
  float gravity_[3]{};
  Phase phase_{Phase::Idle};
  int candidateAxis_{0};
  int candidateSign_{0};
  int candidateCount_{0};
  int activeAxis_{0};
  int firstSign_{0};
  int oppositeCount_{0};
  std::uint32_t firstImpulseAtMs_{0};
  std::uint32_t cooldownStartedAtMs_{0};
};

}  // namespace shake_detector
