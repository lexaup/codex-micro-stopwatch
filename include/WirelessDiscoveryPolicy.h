#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "WirelessHostDiscovery.h"

namespace wireless_discovery_policy {

struct Endpoint {
  std::uint32_t address = 0;
  std::uint16_t port = 0;

  bool valid() const { return address != 0 && port != 0; }
};

struct Candidate {
  const char* version = nullptr;
  const char* tagHex = nullptr;
  Endpoint endpoint{};
};

inline bool selectMatchingService(
    const Candidate* candidates,
    std::size_t count,
    const wireless_host_discovery::BindingTag& expectedTag,
    Endpoint& selected) {
  if (candidates == nullptr) {
    return false;
  }

  for (std::size_t index = 0; index < count; ++index) {
    const auto& candidate = candidates[index];
    if (candidate.version == nullptr || candidate.tagHex == nullptr ||
        std::strcmp(candidate.version, "1") != 0 ||
        !candidate.endpoint.valid()) {
      continue;
    }

    wireless_host_discovery::BindingTag parsed{};
    if (!wireless_host_discovery::parseHex(candidate.tagHex, parsed)) {
      continue;
    }

    std::uint8_t difference = 0;
    for (std::size_t byte = 0; byte < parsed.size(); ++byte) {
      difference |= static_cast<std::uint8_t>(parsed[byte] ^ expectedTag[byte]);
    }
    if (difference == 0) {
      selected = candidate.endpoint;
      return true;
    }
  }

  return false;
}

inline bool shouldTryLegacyFallback(std::uint32_t discoveryFailureCount) {
  return discoveryFailureCount != 0 && discoveryFailureCount % 5 == 0;
}

class DiscoveryBackoff {
 public:
  void recordFailure(std::uint32_t nowMilliseconds) {
    if (failureCount_ != UINT32_MAX) {
      ++failureCount_;
    }
    static constexpr std::uint32_t delays[] = {250, 500, 1000, 2000, 5000};
    const std::size_t delayIndex =
        failureCount_ > 5 ? 4 : static_cast<std::size_t>(failureCount_ - 1);
    delayMilliseconds_ = delays[delayIndex];
    nextAttemptMilliseconds_ = nowMilliseconds + delayMilliseconds_;
  }

  bool due(std::uint32_t nowMilliseconds) const {
    return failureCount_ != 0 &&
           static_cast<std::int32_t>(nowMilliseconds - nextAttemptMilliseconds_) >= 0;
  }

  void reset() {
    failureCount_ = 0;
    delayMilliseconds_ = 0;
    nextAttemptMilliseconds_ = 0;
  }

  std::uint32_t failureCount() const { return failureCount_; }
  std::uint32_t delayMilliseconds() const { return delayMilliseconds_; }

 private:
  std::uint32_t failureCount_ = 0;
  std::uint32_t delayMilliseconds_ = 0;
  std::uint32_t nextAttemptMilliseconds_ = 0;
};

class StartDeadline {
 public:
  void start(std::uint32_t nowMilliseconds) {
    active_ = true;
    startedMilliseconds_ = nowMilliseconds;
  }

  bool expired(std::uint32_t nowMilliseconds) const {
    return active_ &&
           static_cast<std::uint32_t>(nowMilliseconds - startedMilliseconds_) >= 1000;
  }

  void clear() { active_ = false; }
  bool active() const { return active_; }

 private:
  bool active_ = false;
  std::uint32_t startedMilliseconds_ = 0;
};

enum class StartAction : std::uint8_t { None, AbortAndRediscover };

class StartAttempt {
 public:
  void begin(std::uint32_t nowMilliseconds) {
    endpointCached_ = true;
    deadline_.start(nowMilliseconds);
  }

  void authenticatedReady() { deadline_.clear(); }

  StartAction poll(std::uint32_t nowMilliseconds) {
    if (!deadline_.expired(nowMilliseconds)) return StartAction::None;
    deadline_.clear();
    endpointCached_ = false;
    return StartAction::AbortAndRediscover;
  }

  void clear() {
    deadline_.clear();
    endpointCached_ = false;
  }

  bool active() const { return deadline_.active(); }
  bool endpointCached() const { return endpointCached_; }

 private:
  StartDeadline deadline_;
  bool endpointCached_ = false;
};

}  // namespace wireless_discovery_policy
