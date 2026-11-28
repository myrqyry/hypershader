#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"; data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-vendor-api.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
cp -a "$data" "$work/data"
mkdir -p "$work/data/shaders/tests"
cat > "$work/data/shaders/tests/vendor_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.25
uniform float extra; // @min 0 @max 1 @step 0.01 @default 0.2
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,extra,0,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
cat > "$work/data/shaders/tests/tempo_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float alias_bpm; // @audio "bpm" @gain 1 @smooth 0
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 fragColor=float4(audio_bpm/480.,audio_beat_phase,max(abs(alias_bpm-audio_bpm)/480.,max(audio_kick,max(audio_snare,audio_flux))),1);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
inc="$(pkg-config --variable=includedir libobs)/obs"
extra=()
if [[ "${HS_TEST_CONTROLLERS:-0}" == 1 ]]; then
 extra=(-DHS_TEST_CONTROLLERS $(pkg-config --cflags --libs Qt6Network alsa))
fi
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$inc" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/verify-vendor-api.cpp" -o "$work/probe" $(pkg-config --libs Qt6Widgets libobs) "${extra[@]}"
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/probe" "$module" "$work/data") >"$work/result.log" 2>&1 || status=$?
grep '^VENDOR_' "$work/result.log" || tail -30 "$work/result.log"
exit "$status"
