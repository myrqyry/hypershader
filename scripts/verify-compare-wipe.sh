#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"; data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-compare.XXXXXX)"
trap 'rm -rf "$work"' EXIT
cp -a "$data" "$work/data"
mkdir -p "$work/data/shaders/tests" "$work/home"
cat > "$work/data/shaders/tests/compare_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(0.8,0.4,0.2,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
cat > "$work/data/shaders/tests/compare_feedback.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform texture2d hs_history;
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 vec4 old=hs_history.Sample(textureSampler,fragCoord/hs_resolution.xy);
 fragColor=float4(.8+old.r*.001,.4,.2,1);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
python3 - "$work/data/shaders/tests" <<'PYGRAPH'
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=(p/'two_buffer_graph.effect').read_text().replace('return float4(a*output_gain,b*output_gain,0,1);','return float4(.8+a*output_gain*.001,.4+b*.001,.2,1);')
(p/'compare_graph.effect').write_text(s)
PYGRAPH
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-global-compositor.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for name in compare_probe compare_feedback compare_graph; do
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 20 "$work/probe" "$module" "$work/data" "$work/data/shaders/tests/$name.effect" wipe) >"$work/$name.log" 2>&1 || status=$?
 echo "$name"
 grep '^COMPARE_WIPE' "$work/$name.log" || tail -30 "$work/$name.log"
 if [[ "$status" != 0 ]]; then
  tail -15 "$work/$name.log";exit "$status"
 fi
done
