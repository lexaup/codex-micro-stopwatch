// SPDX-License-Identifier: MIT
#include "WirelessProvisioning.h"

#if defined(CODEX_STOPWATCH_WIFI_MIC)

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <mbedtls/base64.h>

#include "WirelessProvisioningJson.h"

namespace wireless_provisioning {
namespace {
constexpr char kNamespace[] = "c152_wifi_mic";
constexpr std::size_t kMaximumRequestBytes = 768;
Preferences preferences;
String request;

bool copyBounded(const char* source, char* destination, std::size_t capacity) {
  if (source == nullptr) return false;
  const std::size_t length = strnlen(source, capacity);
  if (length == 0 || length >= capacity) return false;
  memcpy(destination, source, length + 1);
  return true;
}

void respond(bool ok, std::uint32_t version, const char* error = nullptr) {
  StaticJsonDocument<128> response;
  response["ok"] = ok;
  if (ok) response["version"] = version;
  else response["error"] = error == nullptr ? "invalid" : error;
  serializeJson(response, Serial);
  Serial.println();
}

void provision(const String& line) {
  StaticJsonDocument<1024> document;
  wireless_provisioning_json::Fields fields;
  if (deserializeJson(document, line) != DeserializationError::Ok ||
      !wireless_provisioning_json::parse(document.as<JsonObjectConst>(), fields)) {
    respond(false, 0, "invalid_request");
    return;
  }
  Config config;
  if (!copyBounded(fields.ssid, config.ssid.data(), config.ssid.size()) ||
      !copyBounded(fields.password, config.password.data(), config.password.size()) ||
      !copyBounded(fields.host, config.host.data(), config.host.size())) {
    respond(false, 0, "invalid_field");
    return;
  }
  const unsigned long port = fields.port;
  const char* keyText = fields.networkKey;
  std::size_t keyLength = 0;
  if (port == 0 || port > 65535 || keyText == nullptr ||
      mbedtls_base64_decode(config.networkKey.data(), config.networkKey.size(),
                            &keyLength,
                            reinterpret_cast<const unsigned char*>(keyText),
                            strlen(keyText)) != 0 ||
      keyLength != config.networkKey.size()) {
    respond(false, 0, "invalid_field");
    return;
  }
  config.port = static_cast<std::uint16_t>(port);
  config.version = preferences.getUInt("version", 0) + 1;

  bool ok = preferences.putString("ssid", config.ssid.data()) > 0;
  ok = preferences.putString("password", config.password.data()) > 0 && ok;
  ok = preferences.putString("host", config.host.data()) > 0 && ok;
  ok = preferences.putUShort("port", config.port) == sizeof(config.port) && ok;
  ok = preferences.putBytes("network_key", config.networkKey.data(), config.networkKey.size()) == config.networkKey.size() && ok;
  ok = preferences.putUInt("version", config.version) == sizeof(config.version) && ok;
  respond(ok, config.version, ok ? nullptr : "storage_failed");
  if (ok) {
    Serial.flush();
    delay(250);
    ESP.restart();
  }
  memset(config.password.data(), 0, config.password.size());
  memset(config.networkKey.data(), 0, config.networkKey.size());
}
}  // namespace

bool begin() { return preferences.begin(kNamespace, false); }

bool load(Config& config) {
  config = Config{};
  const String ssid = preferences.getString("ssid", "");
  const String password = preferences.getString("password", "");
  const String host = preferences.getString("host", "");
  const std::size_t keyBytes = preferences.getBytes("network_key", config.networkKey.data(), config.networkKey.size());
  config.port = preferences.getUShort("port", 0);
  config.version = preferences.getUInt("version", 0);
  config.valid = copyBounded(ssid.c_str(), config.ssid.data(), config.ssid.size()) &&
                 copyBounded(password.c_str(), config.password.data(), config.password.size()) &&
                 copyBounded(host.c_str(), config.host.data(), config.host.size()) &&
                 keyBytes == config.networkKey.size() && config.port != 0 && config.version != 0;
  return config.valid;
}

void poll() {
  while (Serial.available() > 0) {
    const char value = static_cast<char>(Serial.read());
    if (value == '\n') {
      if (!request.isEmpty()) provision(request);
      request = "";
    } else if (value != '\r') {
      if (request.length() >= kMaximumRequestBytes) {
        request = "";
        respond(false, 0, "request_too_large");
      } else {
        request += value;
      }
    }
  }
}
}  // namespace wireless_provisioning
#endif
