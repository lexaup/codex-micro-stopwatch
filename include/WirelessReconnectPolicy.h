// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <limits>

namespace wireless_reconnect {

class Backoff {
 public:
  void scheduleImmediate(std::uint32_t now) {
    deadline_ = now;
    scheduled_ = true;
  }

  bool due(std::uint32_t now) const {
    return scheduled_ &&
           static_cast<std::int32_t>(now - deadline_) >= 0;
  }

  void recordFailure(std::uint32_t now) {
    constexpr std::uint32_t delays[] = {1000, 2000, 4000, 8000, 15000};
    const std::uint8_t index =
        failures_ < 4 ? failures_ : static_cast<std::uint8_t>(4);
    deadline_ = now + delays[index];
    scheduled_ = true;
    if (failures_ < std::numeric_limits<std::uint8_t>::max()) ++failures_;
  }

  void reset() {
    deadline_ = 0;
    failures_ = 0;
    scheduled_ = false;
  }

  std::uint8_t failureCount() const { return failures_; }

 private:
  std::uint32_t deadline_ = 0;
  std::uint8_t failures_ = 0;
  bool scheduled_ = false;
};

}  // namespace wireless_reconnect
