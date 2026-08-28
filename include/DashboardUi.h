// SPDX-License-Identifier: MIT
#pragma once

#include <M5GFX.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "SourceSerif4Vlw.h"
#include "SpaceMonoVlw.h"

namespace dashboard {

constexpr int kWidth = 466;
constexpr int kHeight = 466;
constexpr int kCenterX = 233;
constexpr int kQuotaCenterY = 237;
constexpr int kSendRadius = 104;
constexpr int kSectorInnerRadius = kSendRadius + 4;
constexpr int kSectorOuterRadius = 232;
constexpr float kSectorDividerHalfWidth = 1.0f;
constexpr float kSectorPressedHalfWidth = 4.0f;
constexpr int kSectorPressedArcWidth = 6;
constexpr int kAgentLabelRadius = 165;
constexpr int kAgentLabelOpticalOffsetY = -3;
constexpr float kPi = 3.14159265358979323846f;

// Orbital telemetry palette. Keep this compact: status hues come from the Mac,
// while the device chrome stays quiet enough for the quota and alerts to lead.
constexpr std::uint16_t kBackground = 0x0000;    // VOID       #000000
constexpr std::uint16_t kPanel = 0x10C4;         // GRAPHITE   #111820
constexpr std::uint16_t kPanelPressed = 0x1946;  // DEEP STEEL #1D2935
constexpr std::uint16_t kText = 0xEF7E;          // ICE        #E8EEF5
constexpr std::uint16_t kMuted = 0x7C53;         // STEEL      #7D8A98
constexpr std::uint16_t kTrack = 0x2187;         // TRACK      #26323D
constexpr std::uint16_t kAccent = 0x16B6;        // SIGNAL     #12D6B2
constexpr std::uint16_t kVoice = 0x5F17;         // VOICE      #5BE0BD
constexpr std::uint16_t kWarning = 0xFDA9;       // AMBER      #FFB44A
constexpr std::uint16_t kDanger = 0xFAED;        // CORAL      #FF5D6C

enum class AgentStatus : std::uint8_t {
  Unassigned,
  Idle,
  Thinking,
  Complete,
  RequiresInput,
  Error,
  Active,
};

enum class LinkHealth : std::uint8_t {
  Offline,
  BleOnly,
  CodexLive,
};

enum class WifiStatus : std::uint8_t {
  Unavailable,
  Connected,
  Connecting,
  Disconnected,
};

enum class PowerOverlay : std::uint8_t {
  None,
  HoldToPowerOff,
  PoweringOff,
};

enum class UndoFeedback : std::uint8_t {
  None,
  Pending,
  Success,
  Failed,
};

struct ThreadVisual {
  std::uint32_t color = 0;
  float brightness = 0.0f;
  bool focused = false;
};

struct Point {
  std::int16_t x;
  std::int16_t y;
};

struct ArcRange {
  int start;
  int end;
};

struct ArcRanges {
  std::array<ArcRange, 2> values = {};
  int count = 0;
};

struct State {
  std::array<ThreadVisual, 6> threads = {};
  LinkHealth linkHealth = LinkHealth::Offline;
  WifiStatus wifiStatus = WifiStatus::Unavailable;
  std::int8_t batteryPercent = -1;
  bool charging = false;
  bool docked = false;
  bool quotaAvailable = false;
  bool quotaStale = false;
  float remainingPercent = 0.0f;
  std::uint32_t resetInSeconds = 0;
  bool leftPressed = false;
  bool voiceConnecting = false;
  bool rightPressed = false;
  bool sendPressed = false;
  int activeTouchAgent = -1;
  int swipeDirection = -1;
  int completedAgent = -1;
  UndoFeedback undoFeedback = UndoFeedback::None;
  PowerOverlay powerOverlay = PowerOverlay::None;
  float powerHoldProgress = 0.0f;
};

inline int normalizeDegrees(int degrees) {
  int normalized = degrees % 360;
  if (normalized < 0) normalized += 360;
  return normalized;
}

// All dashboard geometry uses zero at twelve o'clock and advances clockwise.
// M5GFX arcs instead use zero at three o'clock, so conversion happens only at
// the arc-call boundary.
inline int logicalSectorCenter(int agent) { return agent * 60; }

inline int toM5GfxAngle(int logicalDegrees) {
  return normalizeDegrees(logicalDegrees + 270);
}

inline ArcRanges sectorArcRanges(int agent) {
  ArcRanges ranges;
  const int start = toM5GfxAngle(logicalSectorCenter(agent) - 30);
  const int unwrappedEnd = start + 60;
  if (unwrappedEnd <= 360) {
    ranges.values[0] = {start, unwrappedEnd};
    ranges.count = 1;
    return ranges;
  }
  ranges.values[0] = {start, 360};
  ranges.values[1] = {0, unwrappedEnd - 360};
  ranges.count = 2;
  return ranges;
}

inline Point pointAtLogicalAngle(int logicalDegrees, int radius) {
  const float radians = logicalDegrees * kPi / 180.0f;
  return {
      static_cast<std::int16_t>(
          std::lround(kCenterX + std::sin(radians) * radius)),
      static_cast<std::int16_t>(
          std::lround(kQuotaCenterY - std::cos(radians) * radius)),
  };
}

inline AgentStatus classify(const ThreadVisual& light) {
  if (light.brightness <= 0.01f) return AgentStatus::Unassigned;

  const int red = (light.color >> 16) & 0xFF;
  const int green = (light.color >> 8) & 0xFF;
  const int blue = light.color & 0xFF;
  const int maximum = std::max(red, std::max(green, blue));
  const int minimum = std::min(red, std::min(green, blue));

  if (maximum - minimum < 48 && maximum > 150) return AgentStatus::Idle;
  if (green > red * 1.12f && green > blue * 1.15f) return AgentStatus::Complete;
  if (blue > red * 1.12f && blue > green * 1.05f) return AgentStatus::Thinking;
  if (red > 150 && green > 70 && green > blue * 1.45f) {
    return AgentStatus::RequiresInput;
  }
  if (red > green * 1.20f && red > blue * 1.20f) return AgentStatus::Error;
  return AgentStatus::Active;
}

inline bool isRunning(AgentStatus status) {
  return status == AgentStatus::Thinking || status == AgentStatus::Active;
}

inline const char* linkHealthLabel(LinkHealth health) {
  switch (health) {
    case LinkHealth::CodexLive: return "CODEX LIVE";
    case LinkHealth::BleOnly: return "BLE ONLY";
    case LinkHealth::Offline: return "OFFLINE";
  }
  return "OFFLINE";
}

template <typename Surface>
std::uint16_t linkHealthColor(Surface& surface, LinkHealth health) {
  switch (health) {
    case LinkHealth::CodexLive: return kVoice;
    case LinkHealth::BleOnly:
      return surface.color565(66, 146, 245);  // same azure as thinking
    case LinkHealth::Offline: return kDanger;
  }
  return kDanger;
}

inline void formatReset(std::uint32_t seconds, char* output, std::size_t size) {
  if (seconds == 0) {
    std::snprintf(output, size, "RESET --");
    return;
  }
  const std::uint32_t days = seconds / 86400;
  const std::uint32_t hours = (seconds % 86400) / 3600;
  const std::uint32_t minutes = (seconds % 3600) / 60;
  if (days > 0) {
    std::snprintf(output, size, "RESET %luD %02luH",
                  static_cast<unsigned long>(days),
                  static_cast<unsigned long>(hours));
  } else if (hours > 0) {
    std::snprintf(output, size, "RESET %luH %02luM",
                  static_cast<unsigned long>(hours),
                  static_cast<unsigned long>(minutes));
  } else {
    std::snprintf(output, size, "RESET %luM",
                  static_cast<unsigned long>(minutes));
  }
}

template <typename Surface>
std::uint16_t rgb888To565(Surface& surface, std::uint32_t color,
                          float brightness = 1.0f) {
  brightness = std::max(0.0f, std::min(1.0f, brightness));
  const auto red = static_cast<std::uint8_t>(((color >> 16) & 0xFF) * brightness);
  const auto green = static_cast<std::uint8_t>(((color >> 8) & 0xFF) * brightness);
  const auto blue = static_cast<std::uint8_t>((color & 0xFF) * brightness);
  return surface.color565(red, green, blue);
}

template <typename Surface>
void centered(Surface& surface, const char* text, int x, int y,
              std::uint16_t color) {
  surface.setTextDatum(middle_center);
  surface.setTextSize(1.0f);
  surface.setTextColor(color);
  surface.drawString(text, x, y);
}

// Curated status palette. The Mac's raw thread colors are treated as semantic
// input (which status), not display output: hues are regraded here so all six
// keys sit in one family with the dial chrome. Amber and coral reuse the
// kWarning/kDanger hues; unknown custom colors pass through untouched.
inline std::uint32_t statusFillRgb(AgentStatus status,
                                   const ThreadVisual& light) {
  switch (status) {
    case AgentStatus::Idle:          return 0xB7C2CD;  // quiet silver
    case AgentStatus::Thinking:      return 0x4292F5;  // azure
    case AgentStatus::Complete:      return 0x2BC96E;  // spring green
    case AgentStatus::RequiresInput: return 0xF7AC42;  // amber, kWarning family
    case AgentStatus::Error:         return 0xF55A68;  // coral, kDanger family
    default:                         return light.color;
  }
}

// Without circular key fills, the label itself carries the semantic Agent hue.
template <typename Surface>
std::uint16_t agentLabelColor(Surface& surface, const ThreadVisual& light,
                              AgentStatus status) {
  if (status == AgentStatus::Unassigned) return kMuted;
  return rgb888To565(surface, statusFillRgb(status, light), light.brightness);
}

template <typename Surface>
void fillAgentSectorArc(Surface& surface, int agent, int outerRadius,
                        int innerRadius, std::uint16_t color) {
  const ArcRanges ranges = sectorArcRanges(agent);
  for (int index = 0; index < ranges.count; ++index) {
    surface.fillArc(kCenterX, kQuotaCenterY, outerRadius, innerRadius,
                    ranges.values[index].start, ranges.values[index].end,
                    color);
  }
}

template <typename Surface>
void drawAgentSectors(Surface& surface, const State& state) {
  for (int i = 0; i < 6; ++i) {
    const AgentStatus status = classify(state.threads[i]);
    if (isRunning(status)) {
      fillAgentSectorArc(surface, i, kSectorOuterRadius, kSectorInnerRadius,
                         kPanel);
    }
    if (state.activeTouchAgent == i) {
      fillAgentSectorArc(surface, i, kSectorOuterRadius, kSectorInnerRadius,
                         kPanelPressed);
    }
  }

  for (int i = 0; i < 6; ++i) {
    const int boundaryAngle = logicalSectorCenter(i) + 30;
    const Point inner =
        pointAtLogicalAngle(boundaryAngle, kSectorInnerRadius);
    const Point outer =
        pointAtLogicalAngle(boundaryAngle, kSectorOuterRadius);
    surface.drawWideLine(inner.x, inner.y, outer.x, outer.y,
                         kSectorDividerHalfWidth, kMuted);
  }

  surface.loadFont(font_data::kSourceSerif4Semibold26Vlw);
  for (int i = 0; i < 6; ++i) {
    const char label[2] = {static_cast<char>('A' + i), '\0'};
    const AgentStatus status = classify(state.threads[i]);
    const Point labelCenter =
        pointAtLogicalAngle(logicalSectorCenter(i), kAgentLabelRadius);
    centered(surface, label, labelCenter.x,
             labelCenter.y + kAgentLabelOpticalOffsetY,
             agentLabelColor(surface, state.threads[i], status));
  }
  surface.unloadFont();

  if (state.activeTouchAgent >= 0 && state.activeTouchAgent < 6) {
    const int agent = state.activeTouchAgent;
    const int startAngle = logicalSectorCenter(agent) - 30;
    const int endAngle = logicalSectorCenter(agent) + 30;
    const Point innerStart =
        pointAtLogicalAngle(startAngle, kSectorInnerRadius);
    const Point outerStart =
        pointAtLogicalAngle(startAngle, kSectorOuterRadius);
    const Point innerEnd =
        pointAtLogicalAngle(endAngle, kSectorInnerRadius);
    const Point outerEnd =
        pointAtLogicalAngle(endAngle, kSectorOuterRadius);
    surface.drawWideLine(innerStart.x, innerStart.y, outerStart.x, outerStart.y,
                         kSectorPressedHalfWidth, kText);
    surface.drawWideLine(innerEnd.x, innerEnd.y, outerEnd.x, outerEnd.y,
                         kSectorPressedHalfWidth, kText);
    fillAgentSectorArc(surface, agent,
                       kSectorInnerRadius + kSectorPressedArcWidth,
                       kSectorInnerRadius, kText);
    fillAgentSectorArc(surface, agent, kSectorOuterRadius,
                       kSectorOuterRadius - kSectorPressedArcWidth, kText);
  }
}

inline void formatRemainingPercent(const State& state, char* output,
                                   std::size_t size) {
  if (!state.quotaAvailable) {
    std::snprintf(output, size, "--%%");
    return;
  }
  const int remaining = std::max(
      0, std::min(100, static_cast<int>(state.remainingPercent + 0.5f)));
  std::snprintf(output, size, "%d%%", remaining);
}

template <typename Surface>
void drawDialShapes(Surface& surface, const State& state) {
  constexpr int outerRadius = 104;
  constexpr int innerRadius = 94;
  surface.fillArc(kCenterX, kQuotaCenterY, outerRadius, innerRadius, 0, 360,
                  kTrack);
  if (state.quotaAvailable) {
    const float remaining =
        std::max(0.0f, std::min(100.0f, state.remainingPercent));
    const std::uint16_t color =
        state.quotaStale
            ? surface.color565(116, 85, 39)
            : (remaining > 20.0f ? kAccent : kWarning);
    surface.fillArc(kCenterX, kQuotaCenterY, outerRadius, innerRadius, 0,
                    static_cast<int>(remaining * 3.6f), color);
  }

  // The inner hairline makes the whole dial discoverable as the Send key.
  surface.fillSmoothCircle(kCenterX, kQuotaCenterY, innerRadius - 3, kTrack);
  surface.fillSmoothCircle(kCenterX, kQuotaCenterY, innerRadius - 6,
                           state.sendPressed ? kPanelPressed : kBackground);
}

template <typename Surface>
void drawSmallText(Surface& surface, const State& state) {
  surface.loadFont(font_data::kSpaceMono18Vlw);

  // The health word is the status light: color and copy distinguish a live
  // Codex session from a bare BLE link, a stale companion, and no link at all.
  // Keeping it inside the dial leaves the six edge keys at their full size.
  centered(surface, linkHealthLabel(state.linkHealth), kCenterX,
           kQuotaCenterY - 69, linkHealthColor(surface, state.linkHealth));
  surface.unloadFont();

  char remaining[8];
  formatRemainingPercent(state, remaining, sizeof(remaining));
  const std::uint16_t remainingColor =
      state.quotaStale ? kWarning : (state.quotaAvailable ? kText : kMuted);
  surface.loadFont(font_data::kSourceSerif4Semibold42Vlw);
  centered(surface, remaining, kCenterX, kQuotaCenterY - 39, remainingColor);
  surface.unloadFont();

  surface.loadFont(font_data::kSpaceMono18Vlw);
  char reset[24];
  formatReset(state.resetInSeconds, reset, sizeof(reset));
  const char* resetLabel = state.quotaAvailable
                               ? reset
                               : (state.quotaStale ? "CHECK COMPANION"
                                                   : "NO QUOTA DATA");
  const std::uint16_t resetColor =
      state.quotaStale ? kMuted : (state.quotaAvailable ? kText : kMuted);
  centered(surface, resetLabel, kCenterX, kQuotaCenterY + 43, resetColor);

  // Compact battery telemetry at the foot of the dial. A bright bolt is the
  // charging affordance; percentage remains readable without relying on color.
  constexpr int kBatteryX = kCenterX - 38;
  constexpr int kBatteryY = kQuotaCenterY + 62;
  constexpr int kBatteryWidth = 29;
  constexpr int kBatteryHeight = 15;
  const int battery = std::max(-1, std::min(100,
      static_cast<int>(state.batteryPercent)));
  const std::uint16_t batteryColor =
      battery < 0 ? kMuted
                  : (state.docked ? kAccent
                                  : (battery <= 20 ? kWarning : kText));

  surface.fillSmoothRoundRect(kBatteryX, kBatteryY, kBatteryWidth,
                              kBatteryHeight, 3, batteryColor);
  surface.fillSmoothRoundRect(kBatteryX + 2, kBatteryY + 2,
                              kBatteryWidth - 4, kBatteryHeight - 4, 2,
                              kBackground);
  surface.fillSmoothRoundRect(kBatteryX + kBatteryWidth, kBatteryY + 4, 3,
                              kBatteryHeight - 8, 1, batteryColor);
  if (battery > 0) {
    const int fillWidth = std::max(2, (kBatteryWidth - 6) * battery / 100);
    surface.fillSmoothRoundRect(kBatteryX + 3, kBatteryY + 3, fillWidth,
                                kBatteryHeight - 6, 1, batteryColor);
  }
  if (state.charging) {
    const int boltX = kBatteryX + kBatteryWidth / 2;
    surface.fillTriangle(boltX, kBatteryY + 1, boltX - 5, kBatteryY + 8,
                         boltX - 1, kBatteryY + 8, kText);
    surface.fillTriangle(boltX - 1, kBatteryY + 7, boltX + 4,
                         kBatteryY + 7, boltX - 3,
                         kBatteryY + kBatteryHeight - 1, kText);
  }

  char batteryLabel[12];
  if (battery < 0) {
    std::snprintf(batteryLabel, sizeof(batteryLabel), "--%%");
  } else {
    std::snprintf(batteryLabel, sizeof(batteryLabel), "%d%%", battery);
  }
  centered(surface, batteryLabel, kCenterX + 21,
           kBatteryY + kBatteryHeight / 2 + 1, batteryColor);

  surface.unloadFont();
}

inline std::uint16_t wifiStatusColor(WifiStatus status) {
  switch (status) {
    case WifiStatus::Connected: return kAccent;
    case WifiStatus::Connecting: return kWarning;
    case WifiStatus::Disconnected: return kDanger;
    case WifiStatus::Unavailable: return kMuted;
  }
  return kMuted;
}

template <typename Surface>
void drawWifiStatus(Surface& surface, const State& state) {
  constexpr int dotY = kQuotaCenterY + 19;
  const std::uint16_t color = wifiStatusColor(state.wifiStatus);
  surface.fillArc(kCenterX, dotY, 38, 32, 220, 320, color);
  surface.fillArc(kCenterX, dotY, 25, 19, 220, 320, color);
  surface.fillSmoothCircle(kCenterX, dotY, 6, color);
}

template <typename Surface>
void drawTransient(Surface& surface, const State& state) {
  const char* message = nullptr;
  std::uint16_t color = kVoice;
  char completed[12];
  if (state.sendPressed) {
    message = "SEND";
    color = kText;
  } else if (state.leftPressed) {
    message = state.voiceConnecting ? "CONNECTING" : "LISTENING";
    color = state.voiceConnecting ? kWarning : kAccent;
  } else if (state.rightPressed) {
    message = "VOICE CHAT";
  } else if (state.swipeDirection >= 0 && state.swipeDirection < 4) {
    static constexpr const char* kSwipeMessages[] = {
        "STICK / UP", "STICK / RIGHT", "STICK / DOWN", "STICK / LEFT"};
    message = kSwipeMessages[state.swipeDirection];
    color = kAccent;
  } else if (state.undoFeedback != UndoFeedback::None) {
    switch (state.undoFeedback) {
      case UndoFeedback::Pending:
        message = "UNDO…";
        color = kText;
        break;
      case UndoFeedback::Success:
        message = "UNDONE";
        color = kAccent;
        break;
      case UndoFeedback::Failed:
        message = "UNDO FAILED";
        color = kDanger;
        break;
      case UndoFeedback::None:
        break;
    }
  } else if (state.completedAgent >= 0) {
    std::snprintf(completed, sizeof(completed), "%c DONE",
                  static_cast<char>('A' + state.completedAgent));
    message = completed;
  }
  if (message == nullptr) return;

  surface.fillSmoothRoundRect(kCenterX - 102, kQuotaCenterY - 32, 204, 64, 18,
                              kBackground);
  surface.fillSmoothRoundRect(kCenterX - 102, kQuotaCenterY - 32, 204, 64, 18,
                              color);
  surface.fillSmoothRoundRect(kCenterX - 98, kQuotaCenterY - 28, 196, 56, 15,
                              kPanel);
  surface.loadFont(font_data::kSpaceMono18Vlw);
  centered(surface, message, kCenterX, kQuotaCenterY + 1, color);
  surface.unloadFont();
}

template <typename Surface>
void drawPowerOverlay(Surface& surface, const State& state) {
  if (state.powerOverlay == PowerOverlay::None) return;

  const bool confirming =
      state.powerOverlay == PowerOverlay::HoldToPowerOff;
  const char* heading = confirming ? "KEEP HOLDING" : "POWERING OFF";
  const char* detail = confirming ? "ALERTS PAUSE" : "RED OR USB WAKE";
  const std::uint16_t color = confirming ? kWarning : kDanger;

  // Power state owns the dial interior. This completely masks the stale quota
  // copy without reaching into the surrounding agent keys.
  constexpr int kOverlayRadius = 104;
  constexpr int kOverlayInnerRadius = 94;
  surface.fillSmoothCircle(kCenterX, kQuotaCenterY, kOverlayRadius, kTrack);
  const float progress = confirming
                             ? std::max(0.0f, std::min(1.0f,
                                   state.powerHoldProgress))
                             : 1.0f;
  surface.fillArc(kCenterX, kQuotaCenterY, kOverlayRadius,
                  kOverlayInnerRadius, 0,
                  static_cast<int>(progress * 360.0f), color);
  surface.fillSmoothCircle(kCenterX, kQuotaCenterY,
                           kOverlayInnerRadius - 3, kPanel);
  surface.loadFont(font_data::kSpaceMono18Vlw);
  centered(surface, heading, kCenterX, kQuotaCenterY - 13, color);
  centered(surface, detail, kCenterX, kQuotaCenterY + 17, kText);
  surface.unloadFont();
}

template <typename Surface>
void render(Surface& surface, const State& state) {
  surface.fillScreen(kBackground);
  drawDialShapes(surface, state);
  drawAgentSectors(surface, state);
  drawSmallText(surface, state);
  drawWifiStatus(surface, state);
  drawTransient(surface, state);
  drawPowerOverlay(surface, state);
}

inline int agentAtPoint(int x, int y) {
  const int dx = x - kCenterX;
  const int dy = y - kQuotaCenterY;
  if (dx * dx + dy * dy <= kSendRadius * kSendRadius) return -1;

  float clockwise = std::atan2(static_cast<float>(dx),
                               static_cast<float>(-dy)) *
                    180.0f / kPi;
  if (clockwise < 0.0f) clockwise += 360.0f;
  return static_cast<int>((clockwise + 30.0f) / 60.0f) % 6;
}

inline bool sendAtPoint(int x, int y) {
  const int dx = x - kCenterX;
  const int dy = y - kQuotaCenterY;
  return dx * dx + dy * dy <= kSendRadius * kSendRadius;
}

}  // namespace dashboard
