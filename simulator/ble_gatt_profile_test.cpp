#include <cassert>

#include "BleGattProfile.h"

int main() {
  using ble_gatt_profile::useCompactProfile;

  assert(useCompactProfile(true, true, false));
  // Wi-Fi audio has enough GATT capacity for the standard BLEHIDDevice
  // profile. Keeping that profile preserves macOS input notifications across
  // reconnects; the compact table is only the USB-mic resource workaround.
  assert(!useCompactProfile(true, false, true));
  assert(!useCompactProfile(true, false, false));
  assert(!useCompactProfile(false, true, true));
}
