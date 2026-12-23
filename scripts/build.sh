#!/bin/bash
# Build a locally signed Apple silicon app without third-party dependencies.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:-$root/build}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
if [[ -e "$out/Downhill.app" || -L "$out/Downhill.app" ]]; then
    echo "Choose a new output directory. Downhill.app already exists here." >&2
    exit 2
fi
temp="$(mktemp -d "${TMPDIR:-/tmp}/downhill-build.XXXXXXXX")"
trap 'rm -rf "$temp"' EXIT
app="$temp/Downhill.app"
res="$app/Contents/Resources"
mkdir -p "$res" "$app/Contents/MacOS" "$temp/Icon.iconset"
cp "$root/tools/Info.plist" "$app/Contents/"
cp "$root/LICENSE" "$res/LICENSE.txt"
plutil -lint "$app/Contents/Info.plist"
xcrun clang++ -std=c++17 -arch arm64 -O3 -DNDEBUG -mmacosx-version-min=14.0 -fobjc-arc -framework Cocoa -framework GameController -framework CoreHaptics -framework IOKit -framework Metal -framework MetalKit -framework QuartzCore -framework AVFoundation -framework AudioToolbox -framework CoreVideo -framework CoreMedia -framework CoreGraphics -framework CoreText \
    "$root/src/Game.mm" -o "$app/Contents/MacOS/Downhill"
for shader in "$root"/src/*.metal; do
    if [[ -f "$shader" ]]; then cp "$shader" "$res/"; fi
done
xcrun swift -module-cache-path "$temp/SwiftCache" "$root/tools/Icon.swift" "$temp/Icon.iconset"
iconutil -c icns "$temp/Icon.iconset" -o "$res/Downhill.icns"
codesign --sign - --timestamp=none "$app"
codesign --verify --strict --deep "$app"
mv "$app" "$out/Downhill.app"
echo "$out/Downhill.app"
