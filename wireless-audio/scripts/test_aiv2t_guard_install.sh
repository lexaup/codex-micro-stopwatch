#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)
guard="$root_dir/launchd/io.github.codex-micro-stopwatch.aiv2t-guard.plist"
installer="$script_dir/install_local_bridge.sh"

test -f "$guard"
plutil -lint "$guard" >/dev/null

test "$(/usr/libexec/PlistBuddy -c 'Print :Label' "$guard")" = \
  "io.github.codex-micro-stopwatch.aiv2t-guard"
test "$(/usr/libexec/PlistBuddy -c 'Print :ProgramArguments:0' "$guard")" = \
  "/usr/bin/open"
test "$(/usr/libexec/PlistBuddy -c 'Print :ProgramArguments:1' "$guard")" = \
  "-W"
test "$(/usr/libexec/PlistBuddy -c 'Print :ProgramArguments:4' "$guard")" = \
  "/Applications/AIv2t.app"
test "$(/usr/libexec/PlistBuddy -c 'Print :RunAtLoad' "$guard")" = "true"
test "$(/usr/libexec/PlistBuddy -c 'Print :KeepAlive' "$guard")" = "true"

grep -Fq 'io.github.codex-micro-stopwatch.aiv2t-guard.plist' "$installer"
grep -Fq 'launchctl bootstrap' "$installer"

echo 'aiv2t-guard-install-test=PASS'
