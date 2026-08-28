// SPDX-License-Identifier: MIT
#include "WirelessAudioTransport.h"

#if defined(CODEX_STOPWATCH_WIFI_MIC)

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>

#include "WirelessAudioCrypto.h"
#include "WirelessAudioProtocol.h"
#include "WirelessDiscoveryPolicy.h"
#include "WirelessDiscoveryScheduler.h"
#include "WirelessHostDiscovery.h"
#include "WirelessReconnectPolicy.h"
#include "WirelessUndoProtocol.h"

namespace wireless_audio_transport {
namespace {
wireless_provisioning::Config activeConfig;
WiFiUDP udp;
IPAddress hostAddress;
std::uint16_t hostPort = 0;
wireless_audio::Key transmitKey{};
wireless_audio::Key receiveKey{};
wireless_host_discovery::BindingTag bindingTag{};
Stats stats;
std::uint64_t sessionID = 0;
std::uint32_t sequence = 0;
std::uint32_t responseHighSequence = 0;
bool responseSeen = false;
bool ready = false;
bool captureActive = false;
std::uint32_t activeGeneration = 0;
std::uint32_t reconnectAttemptStartedMs = 0;
bool reconnectAttemptInFlight = false;
wireless_reconnect::Backoff reconnectBackoff;
wireless_discovery_policy::StartAttempt startAttempt;
wireless_discovery_scheduler::Scheduler discoveryScheduler;
portMUX_TYPE discoveryMux = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t discoveryTaskHandle = nullptr;
bool discoveryCancelRequested = false;
bool discoveryAllowLegacyFallback = false;
ControlEvent pendingControlEvent;
bool controlEventPending = false;
std::uint32_t transportEpoch = 0;
constexpr std::uint32_t kReconnectAttemptTimeoutMs = 12000;

void queueControlEvent(const ControlEvent& event) {
  pendingControlEvent = event;
  controlEventPending = true;
}

void noteTransportReset() {
  ++transportEpoch;
  if (transportEpoch == 0) ++transportEpoch;
  queueControlEvent({ControlEventType::TransportReset, 0, 0, 0});
}

bool derive(const char* label, wireless_audio::Key& output) {
  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return info != nullptr && mbedtls_hkdf(info, nullptr, 0,
      activeConfig.networkKey.data(), activeConfig.networkKey.size(),
      reinterpret_cast<const unsigned char*>(label), strlen(label),
      output.data(), output.size()) == 0;
}

bool sendPacket(wireless_audio::PacketType type, const std::uint8_t* payload,
                std::size_t payloadBytes, std::uint64_t sampleCounter) {
  const wireless_audio::Header header = wireless_audio::makeHeader(
      type, sessionID, sequence++, sampleCounter,
      static_cast<std::uint16_t>(payloadBytes));
  wireless_audio::SealedPacket packet;
  if (!wireless_audio::seal(transmitKey, header, payload, payloadBytes, packet)) return false;
  if (!udp.beginPacket(hostAddress, hostPort)) return false;
  const std::size_t written = udp.write(packet.bytes.data(), packet.size);
  return written == packet.size && udp.endPacket() == 1;
}

void clearSessionState() {
  ready = false;
  responseSeen = false;
  responseHighSequence = 0;
  sessionID = 0;
  sequence = 0;
  startAttempt.clear();
}

void stopNetworkServices() {
  udp.stop();
  MDNS.end();
}

void abortCapture() {
  if (!captureActive) return;
  stopwatch_wireless_mic::stop(activeGeneration);
  captureActive = false;
}

void scheduleOffline(std::uint32_t now, bool immediate);
void markReady();

void discoveryTask(void*) {
  wireless_discovery_scheduler::Endpoint found{};
  const int resultCount = MDNS.queryService("c152host", "udp");
  for (int index = 0; index < resultCount; ++index) {
    const String version = MDNS.txt(index, "v");
    const String tagHex = MDNS.txt(index, "id");
    const IPAddress address = MDNS.address(index);
    const wireless_discovery_policy::Candidate candidate{
        version.c_str(), tagHex.c_str(),
        {static_cast<std::uint32_t>(address), MDNS.port(index)}};
    wireless_discovery_policy::Endpoint selected{};
    if (wireless_discovery_policy::selectMatchingService(
            &candidate, 1, bindingTag, selected)) {
      found = {selected.address, selected.port};
      break;
    }
  }

  if (!found.valid() && discoveryAllowLegacyFallback) {
    IPAddress legacyAddress;
    if (WiFi.hostByName(activeConfig.host.data(), legacyAddress) == 1 &&
        static_cast<std::uint32_t>(legacyAddress) != 0) {
      found = {static_cast<std::uint32_t>(legacyAddress), activeConfig.port};
    }
  }

  portENTER_CRITICAL(&discoveryMux);
  if (discoveryCancelRequested) {
    discoveryScheduler.cancelAfterWorker();
  } else if (found.valid()) {
    discoveryScheduler.complete(found);
  } else {
    discoveryScheduler.fail();
  }
  discoveryTaskHandle = nullptr;
  portEXIT_CRITICAL(&discoveryMux);
  vTaskDelete(nullptr);
}

bool startNetworkDiscovery() {
  stopNetworkServices();
  hostAddress = IPAddress();
  hostPort = 0;
  stats.state = State::Discovering;
  if (!udp.begin(0) || !MDNS.begin("c152-stopwatch")) {
    return false;
  }
  MDNS.addService("c152mic", "udp", activeConfig.port);
  portENTER_CRITICAL(&discoveryMux);
  discoveryCancelRequested = false;
  discoveryAllowLegacyFallback =
      wireless_discovery_policy::shouldTryLegacyFallback(
          reconnectBackoff.failureCount());
  const auto action = discoveryScheduler.request();
  portEXIT_CRITICAL(&discoveryMux);
  if (action != wireless_discovery_scheduler::Action::StartWorker) return false;

  if (xTaskCreatePinnedToCore(discoveryTask, "c152-mdns", 8192, nullptr, 1,
                              &discoveryTaskHandle, 0) != pdPASS) {
    portENTER_CRITICAL(&discoveryMux);
    discoveryScheduler.fail();
    (void)discoveryScheduler.poll();
    discoveryTaskHandle = nullptr;
    portEXIT_CRITICAL(&discoveryMux);
    return false;
  }
  return true;
}

void serviceDiscovery() {
  wireless_discovery_scheduler::Outcome outcome;
  portENTER_CRITICAL(&discoveryMux);
  outcome = discoveryScheduler.poll();
  portEXIT_CRITICAL(&discoveryMux);
  if (outcome.action == wireless_discovery_scheduler::Action::None) return;
  if (outcome.action ==
      wireless_discovery_scheduler::Action::ApplyEndpoint) {
    hostAddress = IPAddress(outcome.endpoint.address);
    hostPort = outcome.endpoint.port;
    Serial.printf("WIFI_MIC host discovered ip=%s port=%u\n",
                  hostAddress.toString().c_str(),
                  static_cast<unsigned>(hostPort));
    markReady();
    return;
  }
  Serial.println("WIFI_MIC discovery no_match");
  scheduleOffline(millis(), false);
}

void scheduleOffline(std::uint32_t now, bool immediate) {
  abortCapture();
  clearSessionState();
  noteTransportReset();
  stopNetworkServices();
  reconnectAttemptInFlight = false;
  stats.state = State::Offline;
  if (immediate) reconnectBackoff.scheduleImmediate(now);
  else reconnectBackoff.recordFailure(now);
}

void markReady() {
  reconnectAttemptInFlight = false;
  reconnectBackoff.reset();
  stats.state = State::Ready;
  Serial.println("WIFI_MIC discovery ready");
}

void serviceConnection() {
  const std::uint32_t now = millis();
  const bool linkConnected = WiFi.status() == WL_CONNECTED;
  const bool wasOperational = stats.state == State::Ready ||
                              stats.state == State::Starting ||
                              stats.state == State::Live;

  if (wasOperational && !linkConnected) {
    scheduleOffline(now, true);
    Serial.println("WIFI_MIC link_lost reconnect=scheduled");
  }

  if (stats.state == State::Discovering) {
    if (!linkConnected) {
      portENTER_CRITICAL(&discoveryMux);
      discoveryCancelRequested = true;
      portEXIT_CRITICAL(&discoveryMux);
    }
    serviceDiscovery();
    return;
  }

  if (stats.state == State::Connecting) {
    if (linkConnected) {
      if (!startNetworkDiscovery()) {
        scheduleOffline(now, false);
        Serial.println("WIFI_MIC reconnect host_setup_failed");
      }
    } else if (reconnectAttemptInFlight &&
               static_cast<std::uint32_t>(now - reconnectAttemptStartedMs) >=
                   kReconnectAttemptTimeoutMs) {
      scheduleOffline(now, false);
      Serial.println("WIFI_MIC reconnect timeout");
    }
    return;
  }

  if (stats.state != State::Offline || !reconnectBackoff.due(now)) return;

  if (linkConnected) {
    if (!startNetworkDiscovery()) {
      scheduleOffline(now, false);
      Serial.println("WIFI_MIC reconnect host_setup_failed");
    }
    return;
  }

  WiFi.disconnect(false, false);
  WiFi.begin(activeConfig.ssid.data(), activeConfig.password.data());
  reconnectAttemptStartedMs = now;
  reconnectAttemptInFlight = true;
  stats.state = State::Connecting;
  Serial.printf("WIFI_MIC reconnect attempt=%u\n",
                static_cast<unsigned>(reconnectBackoff.failureCount() + 1));
}
}  // namespace

bool begin(const wireless_provisioning::Config& config) {
  activeConfig = config;
  if (!activeConfig.valid ||
      !derive("c152-audio-device-to-mac-v1", transmitKey) ||
      !derive("c152-audio-mac-to-device-v1", receiveKey) ||
      !wireless_host_discovery::deriveBindingTag(activeConfig.networkKey,
                                                 bindingTag)) {
    stats.state = State::Unprovisioned;
    return false;
  }
  stats.state = State::Connecting;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);
  WiFi.begin(activeConfig.ssid.data(), activeConfig.password.data());
  const std::uint32_t started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 12000) delay(25);
  if (WiFi.status() != WL_CONNECTED || !startNetworkDiscovery()) {
    scheduleOffline(millis(), true);
    return false;
  }
  transportEpoch = 1;
  controlEventPending = false;
  return true;
}

bool startStream(std::uint32_t generation) {
  if (stats.state != State::Ready) return false;
  esp_wifi_set_ps(WIFI_PS_NONE);
  sessionID = (static_cast<std::uint64_t>(esp_random()) << 32) | esp_random();
  if (sessionID == 0) sessionID = 1;
  sequence = 0;
  responseSeen = false;
  responseHighSequence = 0;
  ready = false;
  if (!stopwatch_wireless_mic::start(generation)) {
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    return false;
  }
  captureActive = true;
  activeGeneration = generation;
  std::uint8_t generationPayload[4]{};
  wireless_undo::encodeGeneration(generation, generationPayload);
  if (!sendPacket(wireless_audio::PacketType::Start, generationPayload,
                  sizeof(generationPayload), 0)) {
    abortCapture();
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    return false;
  }
  stats.state = State::Starting;
  startAttempt.begin(millis());
  return true;
}

bool sendBlock(const stopwatch_wireless_mic::CaptureBlock& block) {
  if (stats.state != State::Starting && stats.state != State::Live) return false;
  const bool ok = sendPacket(wireless_audio::PacketType::Audio,
      reinterpret_cast<const std::uint8_t*>(block.samples.data()),
      block.samples.size() * sizeof(std::int16_t), block.firstSample);
  if (ok) ++stats.sentBlocks; else ++stats.sendFailures;
  return ok;
}

void finishStream(std::uint32_t generation) {
  if (stats.state == State::Starting || stats.state == State::Live) {
    const std::uint32_t tailStarted = millis();
    stopwatch_wireless_mic::CaptureBlock block;
    while (millis() - tailStarted < 100) {
      if (stopwatch_wireless_mic::pop(block, 10)) sendBlock(block);
    }
    sendPacket(wireless_audio::PacketType::Stop, nullptr, 0, 0);
  }
  if (captureActive && activeGeneration == generation) {
    stopwatch_wireless_mic::stop(generation);
    captureActive = false;
  }
  ready = false;
  if (WiFi.status() == WL_CONNECTED) {
    stats.state = State::Ready;
  } else {
    scheduleOffline(millis(), true);
  }
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
}

void pollControl() {
  serviceConnection();
  if (stats.state != State::Ready && stats.state != State::Starting &&
      stats.state != State::Live) {
    return;
  }
  if (stats.state == State::Starting &&
      startAttempt.poll(millis()) ==
          wireless_discovery_policy::StartAction::AbortAndRediscover) {
    Serial.println("WIFI_MIC ready timeout; rediscovering host");
    scheduleOffline(millis(), false);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    return;
  }
  const int length = udp.parsePacket();
  if (length <= 0 || length > static_cast<int>(wireless_audio::kMaximumDatagramBytes)) return;
  std::array<std::uint8_t, wireless_audio::kMaximumDatagramBytes> datagram{};
  const int received = udp.read(datagram.data(), datagram.size());
  std::array<std::uint8_t, wireless_audio::kAudioPayloadBytes> plaintext{};
  std::size_t plaintextBytes = 0;
  if (wireless_audio::open(receiveKey, datagram.data(), received,
      plaintext.data(), plaintext.size(), plaintextBytes) != wireless_audio::OpenResult::Opened) {
    ++stats.authFailures;
    return;
  }
  wireless_audio::Header header;
  memcpy(&header, datagram.data(), sizeof(header));
  const std::uint64_t packetSession = wireless_audio::readBigEndian(header.session_id_be);
  const std::uint32_t packetSequence = static_cast<std::uint32_t>(wireless_audio::readBigEndian(header.sequence_be));
  if (packetSession != sessionID || (responseSeen && packetSequence <= responseHighSequence)) return;
  responseSeen = true;
  responseHighSequence = packetSequence;
  if (header.type == static_cast<std::uint8_t>(wireless_audio::PacketType::Ready) && plaintextBytes == 0) {
    if (stats.state == State::Starting) {
      ready = true;
      startAttempt.authenticatedReady();
      stats.state = State::Live;
    }
    return;
  }

  const auto packetType = static_cast<wireless_audio::PacketType>(header.type);
  wireless_undo::ChannelState channelState = wireless_undo::ChannelState::Other;
  if (stats.state == State::Ready) {
    channelState = wireless_undo::ChannelState::Ready;
  } else if (stats.state == State::Live) {
    channelState = wireless_undo::ChannelState::Live;
  } else if (stats.state == State::Starting) {
    channelState = wireless_undo::ChannelState::Starting;
  }
  if (!wireless_undo::acceptsInboundControl(packetType, channelState)) {
    return;
  }

  wireless_undo::Control control{};
  if (!wireless_undo::decode(packetType, plaintext.data(), plaintextBytes,
                             control)) {
    return;
  }
  switch (packetType) {
    case wireless_audio::PacketType::UndoEligible:
      queueControlEvent({ControlEventType::UndoEligible, control.generation,
                         0, 0});
      break;
    case wireless_audio::PacketType::UndoResult:
      queueControlEvent({ControlEventType::UndoResult, control.generation,
                         control.requestNonce, control.code});
      break;
    case wireless_audio::PacketType::InputInvalidated:
      queueControlEvent({ControlEventType::InputInvalidated,
                         control.generation, 0, control.code});
      break;
    default:
      break;
  }
}

bool popControlEvent(ControlEvent& output) {
  if (!controlEventPending) return false;
  output = pendingControlEvent;
  controlEventPending = false;
  return true;
}

bool sendUndoRequest(std::uint32_t generation, std::uint32_t nonce) {
  if ((stats.state != State::Ready && stats.state != State::Live) ||
      sessionID == 0 || nonce == 0) {
    return false;
  }
  std::uint8_t payload[8]{};
  std::size_t payloadBytes = 0;
  if (!wireless_undo::encode(
          wireless_undo::Control::request(generation, nonce), payload,
          sizeof(payload), payloadBytes)) {
    return false;
  }
  return sendPacket(wireless_audio::PacketType::UndoRequest, payload,
                    payloadBytes, 0);
}

bool sendInvalidation(std::uint32_t generation,
                      wireless_undo::InvalidationReason reason) {
  if ((stats.state != State::Ready && stats.state != State::Live) ||
      sessionID == 0) {
    return false;
  }
  std::uint8_t payload[5]{};
  std::size_t payloadBytes = 0;
  if (!wireless_undo::encode(
          wireless_undo::Control::invalidated(generation, reason), payload,
          sizeof(payload), payloadBytes)) {
    return false;
  }
  return sendPacket(wireless_audio::PacketType::InputInvalidated, payload,
                    payloadBytes, 0);
}

std::uint32_t epoch() { return transportEpoch; }

bool hostReady() { return ready; }
State state() { return stats.state; }
Stats snapshotStats() { return stats; }
}  // namespace wireless_audio_transport
#endif
