#!/bin/bash
# Run on an Apple silicon Mac. Pass --graphics to include the Metal proof run.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/downhill-tests.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT
destination="${2:-$tmp/proofs}"
if [[ "${1:-}" == "--graphics" ]]; then
    mkdir -p "$destination"
    destination="$(cd "$destination" && pwd)"
fi
cd "$tmp"
if [[ -n "${DOWNHILL_APP:-}" ]]; then
   app="$DOWNHILL_APP"
else
   bash "$root/scripts/build.sh" "$tmp"
   app="$tmp/Downhill.app"
fi
codesign --verify --deep --strict "$app"
cmp "$root/LICENSE" "$app/Contents/Resources/LICENSE.txt"
"$app/Contents/MacOS/Downhill" --test
xcrun clang++ -arch arm64 -std=c++17 -O2 -fblocks -I "$root/src" \
    "$root/tests/RideChecks.cpp" -o RideChecks
./RideChecks
xcrun clang++ -arch arm64 -std=c++17 -O2 -fobjc-arc -I "$root/src" -x objective-c++ \
    "$root/tests/ControllerChecks.cpp" -framework Foundation -framework GameController -o ControllerChecks
./ControllerChecks
xcrun clang++ -arch arm64 -std=c++17 -O3 -fobjc-arc "$root/tests/SoundQA.mm" \
    -framework Cocoa -framework MetalKit -framework AVFoundation \
    -framework AudioToolbox -framework AudioUnit -o SoundQA
./SoundQA
if [[ "${1:-}" == "--graphics" ]]; then
    xcrun clang++ -arch arm64 -std=c++17 -O2 -fobjc-arc -I "$root/src" "$root/tests/MovieChecks.mm" \
        -framework AVFoundation -framework AudioToolbox -framework CoreMedia -framework CoreVideo \
        -framework Cocoa -framework AudioUnit -o MovieChecks
    ./MovieChecks "$tmp"
    "$app/Contents/MacOS/Downhill" --proof "$destination"
fi
