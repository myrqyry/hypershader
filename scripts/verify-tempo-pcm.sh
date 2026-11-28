#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-tempo-pcm.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/tempo_pcm.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 fragColor=float4(audio_bpm/480.,audio_beat_phase,audio_bar_phase,1.);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-beat-onsets.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 35 "$work/probe" "$module" "$work/data" "$work/data/shaders/tests/tempo_pcm.effect" tempo) >"$work/result.log" 2>&1 || status=$?
grep '^TEMPO_PCM' "$work/result.log" || true
if [[ "$status" != 0 ]];then tail -50 "$work/result.log";fi
exit "$status"
