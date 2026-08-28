// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

namespace indicator_pulse {

class Timer {
 public:
  explicit Timer(std::uint32_t durationMs) : durationMs_(durationMs) {}

  void press(std::uint32_t now) {
    pressedAtMs_ = now;
    lit_ = true;
  }

  bool update(std::uint32_t now) {
    if (!lit_ || static_cast<std::uint32_t>(now - pressedAtMs_) < durationMs_) {
      return false;
    }
    lit_ = false;
    return true;
  }

  bool lit() const { return lit_; }

 private:
  std::uint32_t durationMs_;
  std::uint32_t pressedAtMs_ = 0;
  bool lit_ = false;
};

}  // namespace indicator_pulse
