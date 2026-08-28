// SPDX-License-Identifier: MIT

#pragma once

namespace ble_security_policy {

template <typename Security>
void applyArduino3(Security& security) {
  // Arduino-ESP32 3.x only marks security as enabled through this overload.
  // Just Works is appropriate for a watch without a keyboard or PIN display.
  security.setForceAuthentication(true);
  security.setAuthenticationMode(true, false, true);
}

}  // namespace ble_security_policy
