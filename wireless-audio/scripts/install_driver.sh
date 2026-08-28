#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bundle="$script_dir/../build/C152WirelessMic.driver"
target="/Library/Audio/Plug-Ins/HAL/C152WirelessMic.driver"

test -d "$bundle"
test ! -L "$bundle"
test "$(defaults read "$bundle/Contents/Info" CFBundleIdentifier)" = "io.github.codex-micro-stopwatch.C152WirelessMic"
test -x "$bundle/Contents/MacOS/C152WirelessMic"
codesign --verify --deep --strict "$bundle"

staging=$(mktemp -d /private/tmp/C152WirelessMic.install.XXXXXX)
trap 'rm -rf "$staging"' EXIT HUP INT TERM
ditto "$bundle" "$staging/C152WirelessMic.driver"
codesign --verify --deep --strict "$staging/C152WirelessMic.driver"

# Keep the privileged command exact and independent of the caller's TMPDIR.
/usr/bin/osascript - "$staging/C152WirelessMic.driver" <<'APPLESCRIPT'
on run argv
    set sourceBundle to item 1 of argv
    set commandText to "set -eu; target='/Library/Audio/Plug-Ins/HAL/C152WirelessMic.driver'; backup='/Library/Audio/Plug-Ins/HAL/C152WirelessMic.driver.previous'; if [ -L \"$target\" ]; then exit 71; fi; if [ -e \"$target\" ]; then rm -rf \"$backup\"; mv \"$target\" \"$backup\"; fi; /usr/bin/ditto " & quoted form of sourceBundle & " \"$target\"; /usr/sbin/chown -R root:wheel \"$target\"; /bin/chmod -R go-w \"$target\""
    do shell script commandText with administrator privileges
end run
APPLESCRIPT

echo "Installed exact input-only driver. Rollback: wireless-audio/scripts/uninstall_driver.sh"
