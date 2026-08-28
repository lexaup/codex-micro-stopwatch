#include <cassert>
#include <cstdint>

#include "ShakeDetector.h"

namespace {

using shake_detector::Detector;
using shake_detector::Sample;

int feed(Detector& detector, std::uint32_t& atMs,
         float xG, float yG = 0.0f, float zG = 1.0f) {
  const bool detected = detector.update({atMs, xG, yG, zG});
  atMs += 20;
  return detected ? 1 : 0;
}

void settle(Detector& detector, std::uint32_t& atMs) {
  for (int index = 0; index < 20; ++index) {
    assert(feed(detector, atMs, 0.0f) == 0);
  }
}

int deliberateShake(Detector& detector, std::uint32_t& atMs) {
  int events = 0;
  events += feed(detector, atMs, 1.30f);
  events += feed(detector, atMs, 1.30f);
  events += feed(detector, atMs, 0.0f);
  events += feed(detector, atMs, -1.30f);
  events += feed(detector, atMs, -1.30f);
  return events;
}

}  // namespace

int main() {
  {
    Detector detector;
    std::uint32_t atMs = 1000;
    settle(detector, atMs);
    assert(deliberateShake(detector, atMs) == 1);
  }

  {
    Detector detector;
    std::uint32_t atMs = 2000;
    settle(detector, atMs);
    int events = 0;
    events += feed(detector, atMs, 1.50f);
    events += feed(detector, atMs, 1.50f);
    events += feed(detector, atMs, 0.0f);
    for (int index = 0; index < 20; ++index) {
      events += feed(detector, atMs, 0.0f);
    }
    assert(events == 0);
  }

  {
    Detector detector;
    std::uint32_t atMs = 3000;
    settle(detector, atMs);
    int events = 0;
    for (int index = 0; index <= 100; ++index) {
      const float x = static_cast<float>(index) / 100.0f;
      const float z = 1.0f - x;
      events += feed(detector, atMs, x, 0.0f, z);
    }
    assert(events == 0);
  }

  {
    Detector detector;
    std::uint32_t atMs = 6000;
    settle(detector, atMs);
    int events = 0;
    for (int index = 0; index < 100; ++index) {
      const float x = (index % 2 == 0) ? 0.40f : -0.40f;
      events += feed(detector, atMs, x);
    }
    for (int index = 0; index < 20; ++index) {
      const float y = (index % 2 == 0) ? 0.50f : -0.50f;
      events += feed(detector, atMs, 0.0f, y);
    }
    assert(events == 0);
  }

  {
    Detector detector;
    std::uint32_t atMs = 10000;
    settle(detector, atMs);
    assert(deliberateShake(detector, atMs) == 1);
    assert(deliberateShake(detector, atMs) == 0);
    while (static_cast<std::uint32_t>(atMs - 10000U) < 2500U) {
      assert(feed(detector, atMs, 0.0f) == 0);
    }
    assert(deliberateShake(detector, atMs) == 1);
  }

  {
    Detector detector;
    std::uint32_t atMs = UINT32_MAX - 460U;
    settle(detector, atMs);
    assert(deliberateShake(detector, atMs) == 1);
  }
}
