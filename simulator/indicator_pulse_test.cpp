#include <cassert>
#include <cstdint>
#include <limits>

#include "IndicatorPulse.h"

int main() {
  indicator_pulse::Timer timer(2500);
  assert(!timer.lit());

  timer.press(1000);
  assert(timer.lit());
  assert(!timer.update(3499));
  assert(timer.lit());
  assert(timer.update(3500));
  assert(!timer.lit());
  assert(!timer.update(3501));

  timer.press(1000);
  timer.press(3000);
  assert(!timer.update(5499));
  assert(timer.lit());
  assert(timer.update(5500));
  assert(!timer.lit());

  const std::uint32_t rolloverStart =
      std::numeric_limits<std::uint32_t>::max() - 999U;
  timer.press(rolloverStart);
  assert(!timer.update(rolloverStart + 2499U));
  assert(timer.lit());
  assert(timer.update(rolloverStart + 2500U));
  assert(!timer.lit());
}
