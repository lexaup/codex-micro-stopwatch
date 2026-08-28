// SPDX-License-Identifier: MIT

#include "WirelessMicCapture.h"

#if defined(CODEX_STOPWATCH_WIFI_MIC)

#include <Arduino.h>
#include <M5Unified.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#if !defined(CODEX_STOPWATCH_DISABLE_M5_MIC_DC_SERVO)
#error "Wi-Fi mic build must gate M5Unified's fixed-rate DC servo"
#endif

namespace {

constexpr std::uint32_t kCaptureTaskStackBytes = 4096;
constexpr UBaseType_t kCaptureTaskPriority = 4;
constexpr std::size_t kDmaFrames = 480;
constexpr std::uint32_t kCaptureTransitionTimeoutMs = 200;

constexpr std::uint8_t kEs8311Address = 0x18;
constexpr std::uint8_t kEs8311AdcPgaRegister = 0x14;
constexpr std::uint8_t kEs8311AdcScaleRegister = 0x16;
constexpr std::uint8_t kEs8311AdcVolumeRegister = 0x17;
constexpr std::uint8_t kEs8311AdcHpfRegister = 0x1C;
constexpr std::uint8_t kEs8311DifferentialInputPga24Db = 0x18;
constexpr std::uint8_t kEs8311AdcScale24Db = 0x04;
constexpr std::uint8_t kEs8311AdcDigitalPlus6Db = 0xCB;
constexpr std::uint8_t kEs8311AdcDynamicHpf = 0x6A;
constexpr std::uint32_t kEs8311I2cFrequency = 100000;
constexpr int kEs8311I2cPort = 1;
constexpr int kEs8311SdaPin = 47;
constexpr int kEs8311SclPin = 48;

stopwatch_wireless_mic::CaptureQueue captureQueue;
std::int16_t captureBuffers[2][stopwatch_wireless_mic::kSamplesPerBlock] = {};
TaskHandle_t captureTask = nullptr;
portMUX_TYPE captureMux = portMUX_INITIALIZER_UNLOCKED;
std::atomic<bool> captureReady{false};
std::atomic<bool> captureStarted{false};
std::atomic<bool> captureRunRequested{false};
std::atomic<std::uint32_t> activeGeneration{0};

bool configureCodecSpeechGain() {
  m5gfx::i2c::i2c_temporary_switcher_t codecBus(
      kEs8311I2cPort, kEs8311SdaPin, kEs8311SclPin);

  bool ok = M5.In_I2C.writeRegister8(
      kEs8311Address, kEs8311AdcVolumeRegister,
      kEs8311AdcDigitalPlus6Db, kEs8311I2cFrequency);
  ok = M5.In_I2C.writeRegister8(
           kEs8311Address, kEs8311AdcScaleRegister,
           kEs8311AdcScale24Db, kEs8311I2cFrequency) &&
       ok;
  ok = M5.In_I2C.writeRegister8(
           kEs8311Address, kEs8311AdcPgaRegister,
           kEs8311DifferentialInputPga24Db, kEs8311I2cFrequency) &&
       ok;
  ok = M5.In_I2C.writeRegister8(
           kEs8311Address, kEs8311AdcHpfRegister,
           kEs8311AdcDynamicHpf, kEs8311I2cFrequency) &&
       ok;

  std::uint8_t pga = 0;
  std::uint8_t scale = 0;
  std::uint8_t volume = 0;
  std::uint8_t hpf = 0;
  ok = M5.In_I2C.readRegister(kEs8311Address, kEs8311AdcPgaRegister,
                              &pga, sizeof(pga), kEs8311I2cFrequency) &&
       ok;
  ok = M5.In_I2C.readRegister(kEs8311Address, kEs8311AdcScaleRegister,
                              &scale, sizeof(scale), kEs8311I2cFrequency) &&
       ok;
  ok = M5.In_I2C.readRegister(kEs8311Address, kEs8311AdcVolumeRegister,
                              &volume, sizeof(volume), kEs8311I2cFrequency) &&
       ok;
  ok = M5.In_I2C.readRegister(kEs8311Address, kEs8311AdcHpfRegister,
                              &hpf, sizeof(hpf), kEs8311I2cFrequency) &&
       ok;
  codecBus.restore();

  return ok && pga == kEs8311DifferentialInputPga24Db &&
         scale == kEs8311AdcScale24Db &&
         volume == kEs8311AdcDigitalPlus6Db &&
         hpf == kEs8311AdcDynamicHpf;
}

bool primeAndConfigureMicrophone() {
  auto config = M5.Mic.config();
  config.sample_rate = stopwatch_wireless_mic::kSampleRate;
  config.input_channel = m5::input_only_right;
  config.dma_buf_len = kDmaFrames;
  config.dma_buf_count = 4;
  config.over_sampling = 1;
  config.magnification = 2;
  config.task_priority = kCaptureTaskPriority;
  M5.Mic.config(config);

  if (!M5.Mic.begin()) return false;
  if (!M5.Mic.record(captureBuffers[0],
                     stopwatch_wireless_mic::kSamplesPerBlock,
                     stopwatch_wireless_mic::kSampleRate)) {
    M5.Mic.end();
    return false;
  }
  const std::uint32_t started = millis();
  while (M5.Mic.isRecording() != 0 && millis() - started < 100) {
    vTaskDelay(1);
  }
  if (M5.Mic.isRecording() != 0) {
    M5.Mic.end();
    return false;
  }
  M5.Mic.end();
  return M5.Mic.begin() && configureCodecSpeechGain();
}

void captureAudio(void*) {
  std::size_t nextBuffer = 0;
  while (captureRunRequested.load(std::memory_order_acquire) &&
         M5.Mic.isRecording() < 2) {
    if (!M5.Mic.record(captureBuffers[nextBuffer],
                       stopwatch_wireless_mic::kSamplesPerBlock,
                       stopwatch_wireless_mic::kSampleRate)) {
      M5.Mic.end();
      captureReady.store(false, std::memory_order_release);
      captureRunRequested.store(false, std::memory_order_release);
      captureStarted.store(false, std::memory_order_release);
      captureTask = nullptr;
      vTaskDelete(nullptr);
      return;
    }
    nextBuffer ^= 1;
  }
  if (captureRunRequested.load(std::memory_order_acquire)) {
    captureReady.store(true, std::memory_order_release);
  }

  while (captureRunRequested.load(std::memory_order_acquire)) {
    while (captureRunRequested.load(std::memory_order_acquire) &&
           M5.Mic.isRecording() >= 2) {
      vTaskDelay(1);
    }
    if (!captureRunRequested.load(std::memory_order_acquire)) break;

    const std::uint32_t generation =
        activeGeneration.load(std::memory_order_acquire);
    portENTER_CRITICAL(&captureMux);
    captureQueue.push(captureBuffers[nextBuffer],
                      stopwatch_wireless_mic::kSamplesPerBlock, generation);
    portEXIT_CRITICAL(&captureMux);

    if (!M5.Mic.record(captureBuffers[nextBuffer],
                       stopwatch_wireless_mic::kSamplesPerBlock,
                       stopwatch_wireless_mic::kSampleRate)) {
      M5.Mic.end();
      captureReady.store(false, std::memory_order_release);
      captureRunRequested.store(false, std::memory_order_release);
      captureStarted.store(false, std::memory_order_release);
      captureTask = nullptr;
      vTaskDelete(nullptr);
      return;
    }
    nextBuffer ^= 1;
  }

  captureReady.store(false, std::memory_order_release);
  captureStarted.store(false, std::memory_order_release);
  captureTask = nullptr;
  vTaskDelete(nullptr);
}

}  // namespace

namespace stopwatch_wireless_mic {

bool begin() {
  if (captureStarted.exchange(true, std::memory_order_acq_rel)) {
    return captureReady.load(std::memory_order_acquire);
  }
  M5.Speaker.end();
  captureRunRequested.store(true, std::memory_order_release);
  if (!primeAndConfigureMicrophone()) {
    captureRunRequested.store(false, std::memory_order_release);
    captureStarted.store(false, std::memory_order_release);
    return false;
  }
  if (xTaskCreate(captureAudio, "wifi_mic_capture", kCaptureTaskStackBytes,
                  nullptr, kCaptureTaskPriority, &captureTask) != pdPASS) {
    M5.Mic.end();
    captureRunRequested.store(false, std::memory_order_release);
    captureStarted.store(false, std::memory_order_release);
    return false;
  }
  const std::uint32_t started = millis();
  while (!captureReady.load(std::memory_order_acquire) &&
         captureStarted.load(std::memory_order_acquire) &&
         millis() - started < kCaptureTransitionTimeoutMs) {
    vTaskDelay(1);
  }
  if (captureReady.load(std::memory_order_acquire)) return true;

  captureRunRequested.store(false, std::memory_order_release);
  M5.Mic.end();
  const std::uint32_t stopStarted = millis();
  while (captureStarted.load(std::memory_order_acquire) &&
         millis() - stopStarted < kCaptureTransitionTimeoutMs) {
    vTaskDelay(1);
  }
  return false;
}

bool suspendForSpeaker() {
  portENTER_CRITICAL(&captureMux);
  const bool streamActive = captureQueue.snapshotStats().active;
  portEXIT_CRITICAL(&captureMux);
  if (streamActive) return false;
  if (!captureStarted.load(std::memory_order_acquire)) return true;

  captureRunRequested.store(false, std::memory_order_release);
  M5.Mic.end();
  const std::uint32_t started = millis();
  while (captureStarted.load(std::memory_order_acquire) &&
         millis() - started < kCaptureTransitionTimeoutMs) {
    vTaskDelay(1);
  }
  return !captureStarted.load(std::memory_order_acquire);
}

bool resumeAfterSpeaker() {
  M5.Speaker.end();
  return begin();
}

bool start(std::uint32_t generation) {
  if (!captureReady.load(std::memory_order_acquire)) return false;
  portENTER_CRITICAL(&captureMux);
  captureQueue.start(generation);
  portEXIT_CRITICAL(&captureMux);
  activeGeneration.store(generation, std::memory_order_release);
  return true;
}

bool pop(CaptureBlock& block, std::uint32_t timeoutMs) {
  const std::uint32_t started = millis();
  do {
    bool available;
    portENTER_CRITICAL(&captureMux);
    available = captureQueue.pop(block);
    portEXIT_CRITICAL(&captureMux);
    if (available) return true;
    if (timeoutMs == 0) return false;
    vTaskDelay(1);
  } while (millis() - started < timeoutMs);
  return false;
}

void stop(std::uint32_t generation) {
  portENTER_CRITICAL(&captureMux);
  captureQueue.stop(generation);
  portEXIT_CRITICAL(&captureMux);
}

Stats snapshotStats() {
  portENTER_CRITICAL(&captureMux);
  const Stats stats = captureQueue.snapshotStats();
  portEXIT_CRITICAL(&captureMux);
  return stats;
}

}  // namespace stopwatch_wireless_mic

#endif  // CODEX_STOPWATCH_WIFI_MIC
