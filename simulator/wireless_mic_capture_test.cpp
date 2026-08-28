#include <array>
#include <cassert>
#include <cstdint>

#include "WirelessMicCapture.h"

namespace {

std::array<std::int16_t, stopwatch_wireless_mic::kSamplesPerBlock> ramp(
    std::int16_t offset) {
  std::array<std::int16_t, stopwatch_wireless_mic::kSamplesPerBlock> samples{};
  for (std::size_t index = 0; index < samples.size(); ++index) {
    samples[index] = static_cast<std::int16_t>(offset + index);
  }
  return samples;
}

}  // namespace

int main() {
  using namespace stopwatch_wireless_mic;

  CaptureQueue queue;
  CaptureBlock block{};
  const auto first = ramp(10);
  const auto second = ramp(20);
  const auto third = ramp(30);

  assert(!queue.pop(block));
  queue.start(7);
  assert(queue.push(first.data(), first.size(), 7));
  assert(queue.pop(block));
  assert(block.generation == 7);
  assert(block.firstSample == 0);
  assert(block.samples.front() == 10);
  assert(block.samples.back() == 489);

  // Capacity is two complete blocks. A third push evicts the oldest block,
  // but the source sample counter remains continuous.
  assert(queue.push(first.data(), first.size(), 7));
  assert(queue.push(second.data(), second.size(), 7));
  assert(queue.push(third.data(), third.size(), 7));
  assert(queue.pop(block));
  assert(block.firstSample == 960);
  assert(block.samples.front() == 20);
  assert(queue.pop(block));
  assert(block.firstSample == 1440);
  assert(block.samples.front() == 30);
  assert(!queue.pop(block));

  const Stats beforeStop = queue.snapshotStats();
  assert(beforeStop.capturedBlocks == 4);
  assert(beforeStop.queueDrops == 1);
  assert(beforeStop.discontinuities == 1);
  assert(beforeStop.queueHighWater == 2);
  assert(beforeStop.active);

  queue.stop(7);
  assert(!queue.push(first.data(), first.size(), 7));
  assert(!queue.push(first.data(), first.size() - 1, 7));
  assert(!queue.pop(block));
  assert(!queue.snapshotStats().active);

  // A new generation resets its source timeline and rejects a stale producer.
  queue.start(8);
  assert(!queue.push(first.data(), first.size(), 7));
  assert(queue.push(first.data(), first.size(), 8));
  assert(queue.pop(block));
  assert(block.generation == 8);
  assert(block.firstSample == 0);
  assert(queue.snapshotStats().staleBlocks == 1);
}
