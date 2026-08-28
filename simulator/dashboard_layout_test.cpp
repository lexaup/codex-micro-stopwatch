#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "DashboardUi.h"

namespace {

struct ArcCall {
  int outerRadius;
  int innerRadius;
  int start;
  int end;
  std::uint16_t color;
};

struct CircleCall {
  int radius;
  std::uint16_t color;
};

struct LineCall {
  int x0;
  int y0;
  int x1;
  int y1;
  int width;
  std::uint16_t color;
};

struct RecordingSurface {
  std::vector<ArcCall> arcs;
  std::vector<CircleCall> circles;
  std::vector<LineCall> lines;
  int roundedRectCount = 0;
  std::vector<std::string> strings;
  std::vector<std::uint16_t> textColors;
  std::vector<const std::uint8_t*> loadedFonts;
  std::uint16_t currentTextColor = 0;

  void fillArc(int, int, int outerRadius, int innerRadius, int start, int end,
               std::uint16_t color) {
    arcs.push_back({outerRadius, innerRadius, start, end, color});
  }
  void fillSmoothCircle(int, int, int radius, std::uint16_t color) {
    circles.push_back({radius, color});
  }
  void drawWideLine(float x0, float y0, float x1, float y1, float width,
                    std::uint16_t color) {
    lines.push_back({static_cast<int>(x0), static_cast<int>(y0),
                     static_cast<int>(x1), static_cast<int>(y1),
                     static_cast<int>(width), color});
  }
  void fillSmoothRoundRect(int, int, int, int, int, std::uint16_t) {
    ++roundedRectCount;
  }
  void fillTriangle(int, int, int, int, int, int, std::uint16_t) {}
  void fillScreen(std::uint16_t) {}
  void loadFont(const std::uint8_t* font) { loadedFonts.push_back(font); }
  void unloadFont() {}
  void setTextDatum(textdatum_t) {}
  void setTextSize(float) {}
  void setTextColor(std::uint16_t color) { currentTextColor = color; }
  void drawString(const char* value, int, int) {
    strings.emplace_back(value);
    textColors.push_back(currentTextColor);
  }
  std::uint16_t color565(int red, int green, int blue) {
    return static_cast<std::uint16_t>(((red & 0xF8) << 8) |
                                      ((green & 0xFC) << 3) | (blue >> 3));
  }
};

void assertWifiColor(dashboard::WifiStatus status, std::uint16_t expected) {
  dashboard::State state;
  state.wifiStatus = status;
  RecordingSurface surface;
  dashboard::drawWifiStatus(surface, state);
  assert(surface.arcs.size() == 2);
  assert(surface.circles.size() == 1);
  assert(surface.strings.empty());
  for (const ArcCall& arc : surface.arcs) assert(arc.color == expected);
  assert(surface.circles.front().color == expected);
}

bool containsString(const RecordingSurface& surface, const char* expected) {
  return std::find(surface.strings.begin(), surface.strings.end(), expected) !=
         surface.strings.end();
}

}  // namespace

int main() {
  const dashboard::ArcRanges sectorA = dashboard::sectorArcRanges(0);
  assert(sectorA.count == 1);
  assert(sectorA.values[0].start == 240);
  assert(sectorA.values[0].end == 300);
  const dashboard::ArcRanges sectorB = dashboard::sectorArcRanges(1);
  assert(sectorB.count == 1);
  assert(sectorB.values[0].start == 300);
  assert(sectorB.values[0].end == 360);
  const dashboard::ArcRanges sectorC = dashboard::sectorArcRanges(2);
  assert(sectorC.count == 1);
  assert(sectorC.values[0].start == 0);
  assert(sectorC.values[0].end == 60);

  assert(dashboard::isRunning(dashboard::AgentStatus::Thinking));
  assert(dashboard::isRunning(dashboard::AgentStatus::Active));
  assert(!dashboard::isRunning(dashboard::AgentStatus::Complete));
  assert(!dashboard::isRunning(dashboard::AgentStatus::RequiresInput));
  assert(!dashboard::isRunning(dashboard::AgentStatus::Error));
  assert(!dashboard::isRunning(dashboard::AgentStatus::Idle));
  assert(!dashboard::isRunning(dashboard::AgentStatus::Unassigned));

  dashboard::State state;
  RecordingSurface sectors;
  dashboard::drawAgentSectors(sectors, state);
  assert(sectors.circles.empty());
  assert(sectors.lines.size() == 6);
  assert(sectors.strings.size() == 6);
  assert((sectors.strings ==
          std::vector<std::string>{"A", "B", "C", "D", "E", "F"}));
  assert(sectors.loadedFonts.size() == 1);
  assert(sectors.loadedFonts.front() ==
         dashboard::font_data::kSourceSerif4Semibold26Vlw);

  state.threads[0].color = 0x4292F5;
  state.threads[0].brightness = 1.0f;
  RecordingSurface runningSector;
  dashboard::drawAgentSectors(runningSector, state);
  assert(runningSector.arcs.size() == 1);
  assert(runningSector.arcs.front().start == 240);
  assert(runningSector.arcs.front().end == 300);
  assert(runningSector.arcs.front().color == dashboard::kPanel);

  state.threads[0] = {};
  state.threads[2].color = 0x00FF00;
  state.threads[2].brightness = 1.0f;
  RecordingSurface completedSector;
  dashboard::drawAgentSectors(completedSector, state);
  assert(completedSector.arcs.empty());
  assert(completedSector.textColors[2] == 0x2E4D);

  state.activeTouchAgent = 2;
  RecordingSurface pressedSector;
  dashboard::drawAgentSectors(pressedSector, state);
  assert(pressedSector.arcs.size() == 3);
  assert(pressedSector.arcs.front().outerRadius == 232);
  assert(pressedSector.arcs.front().innerRadius == 108);
  assert(pressedSector.arcs.front().start == 0);
  assert(pressedSector.arcs.front().end == 60);
  assert(pressedSector.arcs.front().color == dashboard::kPanelPressed);
  assert(pressedSector.lines.size() == 8);
  assert(pressedSector.lines[6].width > pressedSector.lines[0].width);
  assert(pressedSector.lines[7].width > pressedSector.lines[0].width);
  assert(pressedSector.arcs[1].innerRadius == dashboard::kSectorInnerRadius);
  assert(pressedSector.arcs[1].outerRadius >
         pressedSector.arcs[1].innerRadius);
  assert(pressedSector.arcs[1].color == dashboard::kText);
  assert(pressedSector.arcs[2].outerRadius == dashboard::kSectorOuterRadius);
  assert(pressedSector.arcs[2].innerRadius <
         pressedSector.arcs[2].outerRadius);
  assert(pressedSector.arcs[2].color == dashboard::kText);

  state.activeTouchAgent = -1;
  RecordingSurface statusLabels;
  dashboard::drawAgentSectors(statusLabels, state);
  assert(statusLabels.textColors.size() == 6);
  assert(statusLabels.textColors[0] == dashboard::kMuted);
  assert(statusLabels.textColors[2] == 0x2E4D);  // spring green #2BC96E

  assert(dashboard::agentAtPoint(233, 72) == 0);
  assert(dashboard::agentAtPoint(375, 154) == 1);
  assert(dashboard::agentAtPoint(375, 318) == 2);
  assert(dashboard::agentAtPoint(233, 400) == 3);
  assert(dashboard::agentAtPoint(91, 318) == 4);
  assert(dashboard::agentAtPoint(91, 154) == 5);
  assert(dashboard::agentAtPoint(300, 80) == 0);
  assert(dashboard::agentAtPoint(315, 88) == 0);
  assert(dashboard::agentAtPoint(321, 91) == 1);
  assert(dashboard::agentAtPoint(233, 237) == -1);
  assert(dashboard::sendAtPoint(233, 237));
  assert(dashboard::agentAtPoint(233, 133) == -1);
  assert(dashboard::sendAtPoint(233, 133));
  assert(dashboard::agentAtPoint(233, 132) == 0);

  constexpr float kTestPi = 3.14159265358979323846f;
  constexpr float kBoundaryRadius = 190.0f;
  for (int boundary = 0; boundary < 6; ++boundary) {
    const float logicalBoundary = 30.0f + boundary * 60.0f;
    const float before = (logicalBoundary - 1.0f) * kTestPi / 180.0f;
    const float after = (logicalBoundary + 1.0f) * kTestPi / 180.0f;
    const int beforeX = static_cast<int>(std::lround(
        dashboard::kCenterX + std::sin(before) * kBoundaryRadius));
    const int beforeY = static_cast<int>(std::lround(
        dashboard::kQuotaCenterY - std::cos(before) * kBoundaryRadius));
    const int afterX = static_cast<int>(std::lround(
        dashboard::kCenterX + std::sin(after) * kBoundaryRadius));
    const int afterY = static_cast<int>(std::lround(
        dashboard::kQuotaCenterY - std::cos(after) * kBoundaryRadius));
    assert(dashboard::agentAtPoint(beforeX, beforeY) == boundary);
    assert(dashboard::agentAtPoint(afterX, afterY) == (boundary + 1) % 6);
  }

  char quota[8];
  state.quotaAvailable = true;
  state.remainingPercent = 91.6f;
  dashboard::formatRemainingPercent(state, quota, sizeof(quota));
  assert(std::string(quota) == "92%");
  state.linkHealth = dashboard::LinkHealth::CodexLive;
  RecordingSurface quotaCopy;
  dashboard::drawSmallText(quotaCopy, state);
  assert(containsString(quotaCopy, "92%"));
  assert(std::find(quotaCopy.loadedFonts.begin(), quotaCopy.loadedFonts.end(),
                   dashboard::font_data::kSourceSerif4Semibold42Vlw) !=
         quotaCopy.loadedFonts.end());
  assert(!containsString(quotaCopy, "WEEKLY LEFT"));
  assert(!containsString(quotaCopy, "SYNC STALE"));
  assert(!containsString(quotaCopy, "WAITING CODEX"));
  state.quotaAvailable = false;
  dashboard::formatRemainingPercent(state, quota, sizeof(quota));
  assert(std::string(quota) == "--%");

  state.quotaAvailable = true;
  state.remainingPercent = 100.0f;
  RecordingSurface dial;
  dashboard::drawDialShapes(dial, state);
  assert(dial.roundedRectCount == 0);

  assertWifiColor(dashboard::WifiStatus::Connected, dashboard::kAccent);
  assertWifiColor(dashboard::WifiStatus::Connecting, dashboard::kWarning);
  assertWifiColor(dashboard::WifiStatus::Disconnected, dashboard::kDanger);
  assertWifiColor(dashboard::WifiStatus::Unavailable, dashboard::kMuted);

  state.leftPressed = true;
  state.voiceConnecting = true;
  RecordingSurface voiceConnecting;
  dashboard::drawTransient(voiceConnecting, state);
  assert(containsString(voiceConnecting, "CONNECTING"));
  assert(!containsString(voiceConnecting, "LISTENING"));

  state.voiceConnecting = false;
  RecordingSurface voiceLive;
  dashboard::drawTransient(voiceLive, state);
  assert(containsString(voiceLive, "LISTENING"));
  state.leftPressed = false;

  state.completedAgent = 2;
  RecordingSurface completedBanner;
  dashboard::drawTransient(completedBanner, state);
  assert(containsString(completedBanner, "C DONE"));
  assert(!containsString(completedBanner, "A3 DONE"));

  state.completedAgent = -1;
  state.undoFeedback = dashboard::UndoFeedback::Pending;
  RecordingSurface undoPending;
  dashboard::drawTransient(undoPending, state);
  assert(containsString(undoPending, "UNDO…"));

  state.undoFeedback = dashboard::UndoFeedback::Success;
  RecordingSurface undoSuccess;
  dashboard::drawTransient(undoSuccess, state);
  assert(containsString(undoSuccess, "UNDONE"));

  state.undoFeedback = dashboard::UndoFeedback::Failed;
  RecordingSurface undoFailed;
  dashboard::drawTransient(undoFailed, state);
  assert(containsString(undoFailed, "UNDO FAILED"));

  state.powerOverlay = dashboard::PowerOverlay::HoldToPowerOff;
  RecordingSurface powerWins;
  dashboard::render(powerWins, state);
  assert(containsString(powerWins, "KEEP HOLDING"));
  assert(powerWins.strings.back() == "ALERTS PAUSE");
}
