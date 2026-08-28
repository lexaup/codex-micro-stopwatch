#!/bin/sh
set -eu
/usr/bin/osascript <<'APPLESCRIPT'
do shell script "set -eu; target='/Library/Audio/Plug-Ins/HAL/C152WirelessMic.driver'; backup='/Library/Audio/Plug-Ins/HAL/C152WirelessMic.driver.previous'; if [ -L \"$target\" ] || [ -L \"$backup\" ]; then exit 71; fi; rm -rf \"$target\"; if [ -d \"$backup\" ]; then mv \"$backup\" \"$target\"; fi" with administrator privileges
APPLESCRIPT
echo "C152 driver removed; prior exact backup restored when present."
