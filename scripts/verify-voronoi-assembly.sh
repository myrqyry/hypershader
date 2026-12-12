#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
effect="$data/shaders/root/filter.voronoi_assembly.effect"
test -f "$effect" || { echo 'FAIL: Voronoi Assembly effect missing'; exit 1; }
work="$(mktemp -d /tmp/hs-voronoi-XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-voronoi-assembly.cpp" -o "$work/probe" $(pkg-config --libs libobs)
# Original deterministic SDR panoramas with contrasting directional light.
python3 - "$work" <<'PYMAP'
import math,struct,sys
from pathlib import Path
for name,swap in (("warm",False),("cool",True)):
    w,h=128,64
    pixels=bytearray()
    for y in reversed(range(h)):
        for x in range(w):
            u,v=x/w,y/h
            a=math.exp(-((u-.24)**2+(v-.36)**2)*110)
            b=math.exp(-((u-.74)**2+(v-.62)**2)*65)
            r=min(255,int(18+235*a+25*b))
            g=min(255,int(15+105*a+70*b))
            blue=min(255,int(15+25*a+235*b))
            if swap:r,blue=blue,r
            pixels.extend((blue,g,r))
    Path(sys.argv[1],name+".bmp").write_bytes(struct.pack('<2sIHHI',b'BM',54+len(pixels),0,0,54)+struct.pack('<IiiHHIIiiII',40,w,h,1,24,0,len(pixels),0,0,0,0)+pixels)
PYMAP
run_probe() {
    cd "$work/home"
    export HOME="$PWD" XDG_CONFIG_HOME="$PWD"
    if [[ "${HS_ASSEMBLY_HARDWARE:-0}" == 1 ]]; then
        timeout 60 "$work/probe" "$module" "$data" "$effect" "$work/warm.bmp" "$work/cool.bmp"
    else
        LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 60 "$work/probe" "$module" "$data" "$effect" "$work/warm.bmp" "$work/cool.bmp"
    fi
}
(run_probe) > "$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep -E 'Loading up OpenGL on adapter|^info:.*OpenGL' "$work/log" | head -5 || true
grep -E '^ASSEMBLY_(PASS|PERIODIC|RESERVATION)' "$work/log"
grep -q 'Loaded shader: shaders/root/filter.voronoi_assembly.effect' "$work/log"
