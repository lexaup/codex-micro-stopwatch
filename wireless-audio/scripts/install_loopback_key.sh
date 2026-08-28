#!/bin/sh
set -eu
config="$HOME/Library/Application Support/C152WirelessMic/bridge.json"
test -f "$config"
temporary=$(mktemp /private/tmp/C152WirelessMic.key.XXXXXX)
trap 'rm -f "$temporary"' EXIT HUP INT TERM
python3 - "$config" "$temporary" <<'PY'
import base64, json, os, sys
with open(sys.argv[1], "r", encoding="utf-8") as source:
    value = json.load(source)["loopbackKeyBase64"]
key = base64.b64decode(value, validate=True)
if len(key) != 32:
    raise SystemExit("invalid loopback key")
descriptor = os.open(sys.argv[2], os.O_WRONLY | os.O_TRUNC, 0o600)
with os.fdopen(descriptor, "wb") as output:
    output.write(key)
PY
/usr/bin/osascript - "$temporary" <<'APPLESCRIPT'
on run argv
    set sourceKey to item 1 of argv
    set commandText to "set -eu; dir='/Library/Application Support/C152WirelessMic'; target=\"$dir/loopback.key\"; /bin/mkdir -p \"$dir\"; /usr/bin/install -o _coreaudiod -g wheel -m 600 " & quoted form of sourceKey & " \"$target\"; /usr/bin/killall coreaudiod || true"
    do shell script commandText with administrator privileges
end run
APPLESCRIPT
echo "Installed local loopback key and requested Core Audio reload."
