#!/bin/sh
set -eu
: "${FILAMENT_SDK:?Set FILAMENT_SDK to the extracted macOS Filament distribution}"
root=$(cd "$(dirname "$0")/../.." && pwd)
out=${1:-"$root/build/render-lab/filament-route"}
mkdir -p "$(dirname "$out")"
cc -O2 -c "$root/external/yyjson/yyjson.c" -o "$out-json.o"
trap 'rm -f "$out-json.o"' EXIT
c++ -std=c++20 -O2 -I"$FILAMENT_SDK/include" -I"$root/external/yyjson" -I"$root/src" \
    "$root/prototypes/render-lab/filament_route.cpp" "$out-json.o" "$root/build/release/librage-render-world.a" \
    "$FILAMENT_SDK/lib/$(uname -m)"/*.a -framework Metal -framework Foundation \
    -framework Cocoa -framework CoreVideo -framework QuartzCore -framework CoreGraphics \
    -framework IOKit -framework CoreMedia -framework VideoToolbox -lz -o "$out"
