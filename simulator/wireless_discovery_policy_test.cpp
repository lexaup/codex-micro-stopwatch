#include <cassert>
#include <cstdint>

#include "WirelessDiscoveryPolicy.h"

int main() {
  using namespace wireless_discovery_policy;
  wireless_host_discovery::BindingTag expected{};
  assert(wireless_host_discovery::parseHex(
      "27b4fd1e16d287ec4152c310de637f2e", expected));

  const Candidate candidates[] = {
      {"2", "27b4fd1e16d287ec4152c310de637f2e", {1, 49520}},
      {"1", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", {2, 49520}},
      {"1", "27b4fd1e16d287ec4152c310de637f2e", {3, 49521}},
  };
  Endpoint selected{};
  assert(selectMatchingService(candidates, 3, expected, selected));
  assert(selected.address == 3);
  assert(selected.port == 49521);

  const Candidate replacement[] = {
      {"1", "27b4fd1e16d287ec4152c310de637f2e", {4, 49522}},
  };
  assert(selectMatchingService(replacement, 1, expected, selected));
  assert(selected.address == 4);
  assert(selected.port == 49522);

  const Candidate malformed[] = {
      {"1", "27b4", {5, 49520}},
      {"1", "27b4fd1e16d287ec4152c310de637f2x", {6, 49520}},
  };
  assert(!selectMatchingService(malformed, 2, expected, selected));
  assert(!shouldTryLegacyFallback(0));
  assert(!shouldTryLegacyFallback(4));
  assert(shouldTryLegacyFallback(5));
  assert(!shouldTryLegacyFallback(6));
  assert(shouldTryLegacyFallback(10));

  DiscoveryBackoff backoff;
  const std::uint32_t expectedDelays[] = {250, 500, 1000, 2000, 5000, 5000};
  std::uint32_t now = 100;
  for (auto delay : expectedDelays) {
    backoff.recordFailure(now);
    assert(backoff.delayMilliseconds() == delay);
    assert(!backoff.due(now + delay - 1));
    assert(backoff.due(now + delay));
    now += delay;
  }
  backoff.reset();
  assert(backoff.failureCount() == 0);

  StartDeadline deadline;
  deadline.start(0xfffffff0U);
  assert(!deadline.expired(0x000003d7U));
  assert(deadline.expired(0x000003d8U));
  deadline.clear();
  assert(!deadline.active());
}
