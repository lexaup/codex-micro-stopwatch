// SPDX-License-Identifier: MIT

#pragma once

namespace ble_gatt_profile {

constexpr bool useCompactProfile(bool bluedroidEnabled, bool usbMicTarget,
                                 bool wifiMicTarget) {
  (void)wifiMicTarget;
  return bluedroidEnabled && usbMicTarget;
}

}  // namespace ble_gatt_profile

#if defined(CONFIG_BLUEDROID_ENABLED) && defined(CODEX_STOPWATCH_USB_MIC)
#define CODEX_STOPWATCH_COMPACT_BLE_GATT 1
#else
#define CODEX_STOPWATCH_COMPACT_BLE_GATT 0
#endif
