#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module path required}")"
data="$(realpath "${2:-$repo/data}")"
w="$(mktemp -d "${TMPDIR:-/tmp}/hs-harmonic-gpu.XXXXXX")"
trap 'rm -rf "$w"' EXIT
mkdir "$w/home"
cp -a "$data" "$w/data"
fixture="$w/data/shaders/curve-import-test"
mkdir -p "$fixture"
PYTHONPATH="$repo/tools" python3 - "$fixture" <<'PY'
import sys
from pathlib import Path
import numpy as np
import cv2
import diffusion_harmonic as dh
import diffusion_gpu as dg
root=Path(sys.argv[1])
def line(x,left,right):
 return {"points":[[x,0],[x,1/3],[x,2/3],[x,1]],"left":[left,left],"right":[right,right]}
doc={"version":1,"aspect":2,"curves":[line(.25,[1,0,0],[0,1,0]),line(.75,[0,0,1],[1,1,0])]}
fixed,colors=dh.rasterize(doc,32,16)
field,stats=dh.solve(fixed,colors,tolerance=1e-9)
def save(name,rgb):
 rgba=np.concatenate((np.rint(np.clip(rgb,0,1)*255).astype(np.uint8),np.full((16,32,1),255,np.uint8)),axis=2)
 (root/name).write_bytes(np.repeat(np.repeat(rgba,4,axis=0),4,axis=1).tobytes())
save("field.rgba",field)
save("mask.rgba",np.repeat(fixed[:,:,None],3,axis=2))
rgb=np.rint(np.clip(cv2.resize(field,(128,64),interpolation=cv2.INTER_LINEAR),0,1)*255).astype(np.uint8)
(root/"display.rgba").write_bytes(np.concatenate((rgb,np.full((64,128,1),255,np.uint8)),axis=2).tobytes())

(root/"harmonic.effect").write_text(dg.effect(doc,32))
(root/"blank.effect").write_text("""uniform float4x4 ViewProj;
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 PS(VertData v):TARGET{return float4(.17+v.uv.x*.1,.25+v.uv.y*.1,.36,1);}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=PS(v);}}
""")
print("CPU reference",stats,flush=True)
PY
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-diffusion-gpu.cpp" -o "$w/probe" $(pkg-config --libs libobs)
if [[ "${HS_PROBE_CURRENT_DISPLAY:-0}" == 1 ]]; then
 HOME="$w/home" XDG_CONFIG_HOME="$w/home" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" timeout 75 "$w/probe" "$module" "$w/data" "$fixture"
else
 HOME="$w/home" XDG_CONFIG_HOME="$w/home" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 75 "$w/probe" "$module" "$w/data" "$fixture"
fi
