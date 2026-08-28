#include <cassert>
#include <cstdint>
#include <string>

#include "WirelessHostDiscovery.h"

int main() {
  wireless_audio::Key key{};
  for (std::size_t index = 0; index < key.size(); ++index) {
    key[index] = static_cast<std::uint8_t>(index);
  }
  wireless_host_discovery::BindingTag tag{};
  assert(wireless_host_discovery::deriveBindingTag(key, tag));
  assert(wireless_host_discovery::hex(tag) ==
         "27b4fd1e16d287ec4152c310de637f2e");

  wireless_host_discovery::BindingTag decoded{};
  assert(wireless_host_discovery::parseHex(
      "27b4fd1e16d287ec4152c310de637f2e", decoded));
  assert(decoded == tag);
  assert(!wireless_host_discovery::parseHex("27b4", decoded));
  assert(!wireless_host_discovery::parseHex(
      "27b4fd1e16d287ec4152c310de637f2x", decoded));
}
