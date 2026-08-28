#include <cassert>
#include <cstdint>

#include "WirelessDiscoveryPolicy.h"

int main() {
  using namespace wireless_discovery_policy;

  StartAttempt attempt;
  attempt.begin(100);
  assert(attempt.active());
  assert(attempt.endpointCached());
  assert(attempt.poll(1099) == StartAction::None);
  assert(attempt.poll(1100) == StartAction::AbortAndRediscover);
  assert(!attempt.active());
  assert(!attempt.endpointCached());

  attempt.begin(2000);
  attempt.authenticatedReady();
  assert(!attempt.active());
  assert(attempt.endpointCached());
  assert(attempt.poll(9000) == StartAction::None);

  attempt.clear();
  assert(!attempt.endpointCached());

  attempt.begin(0xfffffff0U);
  assert(attempt.poll(0x000003d7U) == StartAction::None);
  assert(attempt.poll(0x000003d8U) == StartAction::AbortAndRediscover);
}
