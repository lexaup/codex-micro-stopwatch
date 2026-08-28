// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <string>

#include "WirelessAudioCrypto.h"

namespace wireless_host_discovery {

constexpr std::size_t kBindingTagBytes = 16;
using BindingTag = std::array<std::uint8_t, kBindingTagBytes>;

bool deriveBindingTag(const wireless_audio::Key& key, BindingTag& output);
std::string hex(const BindingTag& tag);
bool parseHex(const std::string& text, BindingTag& output);

}  // namespace wireless_host_discovery
