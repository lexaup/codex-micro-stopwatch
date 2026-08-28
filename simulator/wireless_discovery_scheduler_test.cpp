#include <cassert>

#include "WirelessDiscoveryScheduler.h"

int main() {
  using namespace wireless_discovery_scheduler;

  Scheduler scheduler;
  assert(scheduler.request() == Action::StartWorker);
  assert(scheduler.state() == State::Running);
  assert(scheduler.request() == Action::None);
  assert(scheduler.poll().action == Action::None);

  scheduler.complete({0x0a000004U, 49520});
  const Outcome matched = scheduler.poll();
  assert(matched.action == Action::ApplyEndpoint);
  assert(matched.endpoint.address == 0x0a000004U);
  assert(matched.endpoint.port == 49520);
  assert(scheduler.state() == State::Idle);
  assert(scheduler.poll().action == Action::None);

  assert(scheduler.request() == Action::StartWorker);
  scheduler.fail();
  assert(scheduler.poll().action == Action::ScheduleRetry);
  assert(scheduler.state() == State::Idle);

  assert(scheduler.request() == Action::StartWorker);
  scheduler.complete({0, 49520});
  assert(scheduler.poll().action == Action::ScheduleRetry);

  assert(scheduler.request() == Action::StartWorker);
  scheduler.cancelAfterWorker();
  assert(scheduler.poll().action == Action::ScheduleRetry);
}
