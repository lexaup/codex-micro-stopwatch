#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)
driver_dir="$root_dir/Driver"
build_dir="$root_dir/build"
bundle="$build_dir/C152WirelessMic.driver"
executable="$bundle/Contents/MacOS/C152WirelessMic"

mkdir -p "$bundle/Contents/MacOS"
cp "$driver_dir/Info.plist" "$bundle/Contents/Info.plist"
xcrun clang -std=c11 -O2 -Wall -Wextra -Werror -fvisibility=hidden -bundle \
    "$driver_dir/C152WirelessMic.c" \
    "$driver_dir/C152LoopbackReceiver.c" \
    "$driver_dir/C152RingBuffer.c" \
    -framework CoreAudio -framework CoreFoundation -framework Security \
    -o "$executable"
codesign --force --sign - "$bundle"
printf '%s\n' "$bundle"
