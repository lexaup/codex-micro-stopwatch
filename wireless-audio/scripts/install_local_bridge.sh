#!/bin/sh
set -eu
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)
executable="$root_dir/.build/release/c152-audio-bridge"
support="$HOME/Library/Application Support/C152WirelessMic"
config="$support/bridge.json"
installed="$support/bin/c152-audio-bridge"
wrapper="$HOME/Applications/C152 Wireless Audio Bridge.app"
wrapper_executable="$wrapper/Contents/MacOS/c152-audio-bridge"
logs="$HOME/Library/Logs/C152WirelessMic"
agent="$HOME/Library/LaunchAgents/io.github.codex-micro-stopwatch.audio-bridge.plist"
aiv2t_agent="$HOME/Library/LaunchAgents/io.github.codex-micro-stopwatch.aiv2t-guard.plist"
test -x "$executable"
test -f "$config"
test -d "/Applications/AIv2t.app"
python3 - "$config" <<'PY'
import json
import sys

with open(sys.argv[1], "r", encoding="utf-8") as source:
    mode = json.load(source).get("audioMode", "virtual-input")
if mode not in {"virtual-input", "aiv2t-direct"}:
    raise SystemExit("unsupported local audioMode")
PY
mkdir -p "$support/bin" "$logs" "$HOME/Library/LaunchAgents" "$wrapper/Contents/MacOS"
ditto "$executable" "$installed"
ditto "$executable" "$wrapper_executable"
chmod 700 "$installed" "$wrapper_executable"
cat > "$wrapper/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleDevelopmentRegion</key><string>zh_CN</string>
<key>CFBundleExecutable</key><string>c152-audio-bridge</string>
<key>CFBundleIdentifier</key><string>io.github.codex-micro-stopwatch.C152AudioBridge</string>
<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
<key>CFBundleName</key><string>C152 Wireless Audio Bridge</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>LSUIElement</key><true/>
</dict></plist>
PLIST
codesign --force --sign - \
    --identifier io.github.codex-micro-stopwatch.C152AudioBridge \
    --requirements '=designated => identifier "io.github.codex-micro-stopwatch.C152AudioBridge"' \
    "$wrapper"
codesign --verify --strict --verbose=2 "$wrapper"
designated_requirement=$(codesign -d -r- "$wrapper" 2>&1)
case "$designated_requirement" in
    *'designated => identifier "io.github.codex-micro-stopwatch.C152AudioBridge"'*) ;;
    *) echo "Local C152 audio bridge has an unstable signing requirement." >&2; exit 1 ;;
esac
sed -e "s|__BRIDGE_EXECUTABLE__|$wrapper_executable|g" \
    -e "s|__BRIDGE_CONFIG__|$config|g" \
    -e "s|__BRIDGE_STDOUT__|$logs/stdout.log|g" \
    -e "s|__BRIDGE_STDERR__|$logs/stderr.log|g" \
    "$root_dir/launchd/io.github.codex-micro-stopwatch.audio-bridge.plist.example" > "$agent"
plutil -lint "$agent"
chmod 600 "$agent"
ditto "$root_dir/launchd/io.github.codex-micro-stopwatch.aiv2t-guard.plist" \
    "$aiv2t_agent"
plutil -lint "$aiv2t_agent"
chmod 600 "$aiv2t_agent"
launchctl bootout "gui/$(id -u)/io.github.codex-micro-stopwatch.aiv2t-guard" 2>/dev/null || true
if ! launchctl bootstrap "gui/$(id -u)" "$aiv2t_agent"; then
    sleep 0.25
    launchctl bootstrap "gui/$(id -u)" "$aiv2t_agent"
fi
launchctl bootout "gui/$(id -u)/io.github.codex-micro-stopwatch.audio-bridge" 2>/dev/null || true
if ! launchctl bootstrap "gui/$(id -u)" "$agent"; then
    sleep 0.25
    launchctl bootstrap "gui/$(id -u)" "$agent"
fi
echo "AIv2t guard and local C152 audio bridge LaunchAgents installed."
