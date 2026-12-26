#!/bin/bash
# Build Downhill.exe with MinGW-w64, on Linux, in MSYS2 or in WSL. Nothing has to be installed on the PC that runs it.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="${1:-$here/../build/windows}"
mkdir -p "$out"
cxx="${CXX:-$(command -v x86_64-w64-mingw32-g++-posix || command -v x86_64-w64-mingw32-g++ || echo g++)}"
rc="${WINDRES:-$(command -v x86_64-w64-mingw32-windres || echo windres)}"
inc=()
if [[ -n "${VULKAN_HEADERS:-}" ]]; then inc+=(-I"$VULKAN_HEADERS"); fi
(cd "$here" && "$rc" Downhill.rc -O coff -o "$out/res.o")
"$cxx" -std=c++20 -O3 -DNDEBUG -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -D__USE_MINGW_ANSI_STDIO=1 -msse4.2 -Wall -Wno-unknown-pragmas -Wno-missing-field-initializers "${inc[@]}" ${CXXFLAGS:-} \
    "$here/Game.cpp" "$out/res.o" -o "$out/Downhill.exe" -municode -mwindows -static \
    -lole32 -luuid -lksuser -lmfuuid -lshell32 -luser32 -lgdi32 -ladvapi32 -lwintrust -lcrypt32 -lwinhttp -lbcrypt
rm -f "$out/res.o"
cp "$here/../LICENSE" "$out/LICENSE.txt"
cp "$here/third_party/FONTS.txt" "$out/FONTS.txt"
cp "$here/third_party/AUDIO.txt" "$out/AUDIO.txt"
mkdir -p "$out/courses"
for f in "$here"/courses/*.course "$here"/courses/*.dhc; do [[ -f "$f" ]] && cp "$f" "$out/courses/"; done
mkdir -p "$out/voice/her" # the announcers' lines, his and hers; a player's own files there are left alone
for f in "$here"/voice/*.ogg "$here"/voice/lines.txt; do [[ -f "$f" ]] && cp "$f" "$out/voice/"; done
for f in "$here"/voice/her/*.ogg; do [[ -f "$f" ]] && cp "$f" "$out/voice/her/"; done
echo "$out/Downhill.exe"
