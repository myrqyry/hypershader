#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
shader="$(realpath "$1")"; provider="$(realpath "$2")"; provider_data="$(realpath "$3")"
fixture="$(realpath "$4")"
work="$(mktemp -d /tmp/hs-artwork-palette.XXXXXX)"
echo "Evidence: $work"
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$repo/data/." "$work/data/"
cat > "$work/data/shaders/tests/artwork_palette_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float4 hs_artwork_accent;
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 fragColor=float4(lerp(float3(0,0.6,0),hs_artwork_accent.rgb,hs_artwork_accent.a),1);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
g++ -std=c++20 -O2 -fPIC -pthread -I"$repo/src" -I"$fixture" -I/usr/local/include/obs "$repo/scripts/verify-artwork-palette-obs.cpp" -o "$work/probe" $(pkg-config --cflags --libs Qt6Widgets x11) -lobs
if ! (cd "$work/home"; HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/probe" "$shader" "$work/data" "$provider" "$provider_data") >"$work/result.log" 2>&1; then
 tail -45 "$work/result.log";exit 1
fi
grep -E '^PALETTE_(CHECK|PIXELS)' "$work/result.log"
