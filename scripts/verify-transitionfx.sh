#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:?data}")"
work="$(mktemp -d /tmp/hs-tfx.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
python3 - "$work/mask.bmp" <<'PYMASK'
import struct,sys
w,h=16,16
row=bytes([255,255,255])*8+bytes([0,0,0])*8
pixels=row*h
with open(sys.argv[1],'wb') as f:
    f.write(struct.pack('<2sIHHI',b'BM',54+len(pixels),0,0,54))
    f.write(struct.pack('<IiiHHIIiiII',40,w,h,1,24,0,len(pixels),0,0,0,0))
    f.write(pixels)
PYMASK
export HS_TFX_MASK="$work/mask.bmp"
for n in fade iris flower_iris diamond diamond_band box linear_wipe sliding_doors corner_wipe split wavy_curtain radial_wipe fan ripple_rings orbit_rings tiles spiral_tiles box_roll polka_dots blinds slice stripe_cascade spiral random_tiles dissolve wind cross_wipe tv_switch_off hexagon triangle checkerboard pixelate texture_mask; do
 test -s "$data/shaders/root/transitionfx/transition.tfx_$n.effect" || { echo "MISSING $n"; exit 1; }
done
width="${HS_TFX_WIDTH:-160}"
height="${HS_TFX_HEIGHT:-96}"
[[ "$width" =~ ^[0-9]{2,3}$ && "$height" =~ ^[0-9]{2,3}$ ]] || exit 2
g++ -std=c++17 -O2 -DHS_TEST_WIDTH="$width" -DHS_TEST_HEIGHT="$height" -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-transitionfx.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
run_probe() {
  cd "$work/home"
  export HOME="$PWD" XDG_CONFIG_HOME="$PWD"
  if [[ "${HS_TFX_HARDWARE:-0}" == 1 ]]; then
    timeout 200 "$work/probe" "$module" "$data"
  else
    MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 200 "$work/probe" "$module" "$data"
  fi
}
(run_probe) >"$work/log" 2>&1 || status=$?
grep '^info: Loading up OpenGL on adapter' "$work/log" || true
grep -E '^(TFX_(TRANSITION |TRANSITION_TOTAL|MASK|SLICE_START)|VFX_(BEHAVIOR|EMBER_PARTICLES|EDGE|FRACTURE|PORTAL|STARS|SPATIAL))' "$work/log" || tail -60 "$work/log"
if [[ -n "${HS_TFX_LOG:-}" ]]; then cp "$work/log" "$HS_TFX_LOG"; fi
exit "$status"
