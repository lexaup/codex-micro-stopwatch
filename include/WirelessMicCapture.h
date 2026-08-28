// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace stopwatch_wireless_mic {

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kBlockDurationMs = 10;
constexpr std::size_t kSamplesPerBlock =
    kSampleRate * kBlockDurationMs / 1000;
constexpr std::size_t kQueueCapacity = 2;

struct CaptureBlock {
  std::uint32_t generation = 0;
  std::uint64_t firstSample = 0;
  std::array<std::int16_t, kSamplesPerBlock> samples{};
};

struct Stats {
  std::uint64_t capturedBlocks = 0;
  std::uint64_t queueDrops = 0;
  std::uint64_t staleBlocks = 0;
  std::uint64_t inactiveBlocks = 0;
  std::uint64_t invalidBlocks = 0;
  std::uint64_t discontinuities = 0;
  std::uint32_t queueHighWater = 0;
  bool active = false;
};

// Fixed-capacity queue policy shared by the real capture task and host tests.
// Synchronization remains the caller's responsibility so the firmware can use
// a FreeRTOS critical section without imposing host-only primitives here.
class CaptureQueue {
 public:
  void start(std::uint32_t generation) {
    generation_ = generation;
    nextSample_ = 0;
    readIndex_ = 0;
    count_ = 0;
    stats_.active = true;
  }

  void stop(std::uint32_t generation) {
    if (!stats_.active || generation != generation_) return;
    count_ = 0;
    readIndex_ = 0;
    stats_.active = false;
  }

  bool push(const std::int16_t* samples, std::size_t sampleCount,
            std::uint32_t generation) {
    if (samples == nullptr || sampleCount != kSamplesPerBlock) {
      ++stats_.invalidBlocks;
      return false;
    }
    if (!stats_.active) {
      ++stats_.inactiveBlocks;
      return false;
    }
    if (generation != generation_) {
      ++stats_.staleBlocks;
      return false;
    }

    CaptureBlock block;
    block.generation = generation;
    block.firstSample = nextSample_;
    std::memcpy(block.samples.data(), samples,
                kSamplesPerBlock * sizeof(std::int16_t));
    nextSample_ += kSamplesPerBlock;
    ++stats_.capturedBlocks;

    if (count_ == kQueueCapacity) {
      readIndex_ = (readIndex_ + 1) % kQueueCapacity;
      --count_;
      ++stats_.queueDrops;
      ++stats_.discontinuities;
    }

    const std::size_t writeIndex = (readIndex_ + count_) % kQueueCapacity;
    blocks_[writeIndex] = block;
    ++count_;
    if (count_ > stats_.queueHighWater) {
      stats_.queueHighWater = static_cast<std::uint32_t>(count_);
    }
    return true;
  }

  bool pop(CaptureBlock& block) {
    if (!stats_.active || count_ == 0) return false;
    block = blocks_[readIndex_];
    readIndex_ = (readIndex_ + 1) % kQueueCapacity;
    --count_;
    return true;
  }

  Stats snapshotStats() const { return stats_; }

 private:
  std::array<CaptureBlock, kQueueCapacity> blocks_{};
  std::size_t readIndex_ = 0;
  std::size_t count_ = 0;
  std::uint32_t generation_ = 0;
  std::uint64_t nextSample_ = 0;
  Stats stats_{};
};

bool begin();
bool suspendForSpeaker();
bool resumeAfterSpeaker();
bool start(std::uint32_t generation);
bool pop(CaptureBlock& block, std::uint32_t timeoutMs);
void stop(std::uint32_t generation);
Stats snapshotStats();

}  // namespace stopwatch_wireless_mic
