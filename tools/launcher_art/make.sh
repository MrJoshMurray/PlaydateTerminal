#!/bin/sh
# Regenerates Source/launcher/launchImage.png by running a tiny app in the Simulator.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
sdk=${PLAYDATE_SDK_PATH:-$HOME/Developer/PlaydateSDK}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/src" "$root/Source/launcher"
cp "$root/tools/launcher_art/main.lua" "$root/Source/modem_anim.lua" "$tmp/src/"
printf 'name=Launcher art\nbundleID=com.example.launcherart\nversion=1\nbuildNumber=1\n' > "$tmp/src/pdxinfo"
"$sdk/bin/pdc" "$tmp/src" "$tmp/art.pdx"
"$sdk/bin/Playdate Simulator.app/Contents/MacOS/Playdate Simulator" "$tmp/art.pdx" "$root/Source/launcher/launchImage.png"
