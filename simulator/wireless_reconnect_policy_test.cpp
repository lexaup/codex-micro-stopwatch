#include <cassert>
#include <cstdint>

#include "WirelessReconnectPolicy.h"

int main() {
  using wireless_reconnect::Backoff;

  Backoff backoff;
  assert(!backoff.due(100));

  backoff.scheduleImmediate(100);
  assert(backoff.due(100));

  constexpr std::uint32_t delays[] = {1000, 2000, 4000, 8000, 15000, 15000};
  std::uint32_t now = 100;
  for (std::uint32_t delay : delays) {
    backoff.recordFailure(now);
    assert(!backoff.due(now + delay - 1));
    assert(backoff.due(now + delay));
    now += delay;
  }
  assert(backoff.failureCount() == 6);

  backoff.reset();
  assert(backoff.failureCount() == 0);
  assert(!backoff.due(now));

  Backoff wrapping;
  constexpr std::uint32_t nearWrap = UINT32_MAX - 499;
  wrapping.scheduleImmediate(nearWrap);
  wrapping.recordFailure(nearWrap);
  assert(!wrapping.due(499));
  assert(wrapping.due(500));
}
