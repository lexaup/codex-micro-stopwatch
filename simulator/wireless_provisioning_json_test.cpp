#include <ArduinoJson.h>

#include <cassert>
#include <cstring>

#include "WirelessProvisioningJson.h"

int main() {
  StaticJsonDocument<1024> document;
  assert(deserializeJson(
             document,
             R"({"op":"provision","ssid":"test24","password":"testpass","host":"test.local","port":49520,"network_key":"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="})") ==
         DeserializationError::Ok);

  wireless_provisioning_json::Fields fields;
  assert(wireless_provisioning_json::parse(document.as<JsonObjectConst>(), fields));
  assert(strcmp(fields.ssid, "test24") == 0);
  assert(strcmp(fields.password, "testpass") == 0);
  assert(strcmp(fields.host, "test.local") == 0);
  assert(fields.port == 49520);
  assert(strlen(fields.networkKey) == 44);
}
