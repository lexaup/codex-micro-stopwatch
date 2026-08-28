// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstdint>

#include "WirelessAudioCrypto.h"

namespace wireless_provisioning {

struct Config {
  std::array<char, 33> ssid{};
  std::array<char, 65> password{};
  std::array<char, 64> host{};
  std::uint16_t port = 49520;
  wireless_audio::Key networkKey{};
  std::uint32_t version = 0;
  bool valid = false;
};

bool begin();
bool load(Config& config);
void poll();

}  // namespace wireless_provisioning
