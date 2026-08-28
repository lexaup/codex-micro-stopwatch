// SPDX-License-Identifier: MIT
#pragma once

#include <ArduinoJson.h>

#include <cstring>

namespace wireless_provisioning_json {

struct Fields {
  const char* ssid = nullptr;
  const char* password = nullptr;
  const char* host = nullptr;
  const char* networkKey = nullptr;
  unsigned long port = 0;
};

inline bool parse(JsonObjectConst document, Fields& fields) {
  const char* operation = document["op"].as<const char*>();
  if (document.size() != 6 || operation == nullptr ||
      strcmp(operation, "provision") != 0) {
    return false;
  }
  fields.ssid = document["ssid"].as<const char*>();
  fields.password = document["password"].as<const char*>();
  fields.host = document["host"].as<const char*>();
  fields.port = document["port"] | 0UL;
  fields.networkKey = document["network_key"].as<const char*>();
  return true;
}

}  // namespace wireless_provisioning_json
