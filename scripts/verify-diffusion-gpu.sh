#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module path required}")"
data="$(realpath "${2:-$repo/data}")"
case_name="${3:-linear}"
case "$case_name" in linear|curved|dense|gradient|random|texture|odd) ;; *) echo "Unknown case: $case_name" >&2; exit 2;; esac
w="$(mktemp -d "${TMPDIR:-/tmp}/hs-harmonic-gpu.XXXXXX")"
trap 'rm -rf "$w"' EXIT
mkdir "$w/home"
cp -a "$data" "$w/data"
fixture="$w/data/shaders/curve-import-test"
mkdir -p "$fixture"
PYTHONPATH="$repo/tools" python3 - "$fixture" "$case_name" <<'PY'
import sys
from pathlib import Path
import numpy as np
import cv2
import diffusion_harmonic as dh
import diffusion_gpu as dg
root=Path(sys.argv[1])
def line(x,left,right):
 return {"points":[[x,0],[x,1/3],[x,2/3],[x,1]],"left":[left,left],"right":[right,right]}
case=sys.argv[2]
doc={"version":1,"aspect":2,"curves":[line(.25,[1,0,0],[0,1,0]),line(.75,[0,0,1],[1,1,0])]}
extent=32
if case in ("curved","odd"):
 extent=37 if case=="odd" else 64
 doc={"version":1,"aspect":1,"curves":[
 {"points":[[.18,0],[.18,.65],[.82,.35],[.82,1]],"left":[[.9,.1,.2],[.2,.8,.4]],"right":[[.1,.2,.9],[.9,.8,.2]]},
 {"points":[[0,.72],[.35,.2],[.65,.8],[1,.28]],"left":[[.2,.3,.9],[.8,.4,.2]],"right":[[.8,.9,.1],[.1,.5,.8]]}]}
elif case=="dense":
 extent=64
 doc={"version":1,"aspect":1,"curves":[line((i+.5)/32,[i/32,.2,.8],[.8,.5,1-i/32]) for i in range(32)]}
elif case=="gradient":
 extent=64
 doc={"version":1,"aspect":1,"curves":[]}
 for i in range(32):
  c=line((i+.5)/32,[i/32,.2,.8],[.8,.5,1-i/32])
  c["left"][1]=[.1,.9,(i+.5)/32]
  c["right"][1]=[.3,(i+.5)/32,.1]
  doc["curves"].append(c)
elif case in ("random","texture"):
 extent=64 if case=="texture" else 16
 rng=np.random.default_rng(73)
 doc={"version":1,"aspect":1,"curves":[
 {"points":rng.random((4,2)).tolist(),"left":rng.random((2,3)).tolist(),"right":rng.random((2,3)).tolist()} for _ in range(32)]}
w,h=dg.grid_size(doc,extent)
fixed,colors=dh.rasterize(doc,w,h)
field,stats=dh.solve(fixed,colors,tolerance=1e-9)
fw,fh=(128,64) if case=="linear" else (64,64)
def save(name,rgb,mode=cv2.INTER_NEAREST_EXACT):
 resized=cv2.resize(rgb.astype(np.float64),(fw,fh),interpolation=mode)
 rgba=np.zeros((64,128,4),np.uint8);rgba[:,:,3]=255
 x,y=(128-fw)//2,(64-fh)//2
 rgba[y:y+fh,x:x+fw,:3]=np.rint(np.clip(resized,0,1)*255).astype(np.uint8)
 (root/name).write_bytes(rgba.tobytes())
save("field.rgba",field)
save("mask.rgba",np.repeat(fixed[:,:,None],3,axis=2))
save("display.rgba",field,cv2.INTER_LINEAR)
if case=="texture":
 from PIL import Image
 shader,atlas=dg.texture_effect(doc,extent)
 Image.fromarray(atlas).save(root/"constraints.png")
 changed=atlas.copy()
 changed[:h,:2*w]=255-changed[:h,:2*w]
 Image.fromarray(changed).save(root/"changed.png")
 save("changed-field.rgba",1-field)

 wrong=atlas.copy();wrong[-1,0]=[0,0,0]
 Image.fromarray(wrong).save(root/"wrong.png")
 Image.fromarray(atlas[:,:-1]).save(root/"wrong-size.png")
 (root/"harmonic.effect").write_text(shader)
else:
 (root/"harmonic.effect").write_text(dg.effect(doc,extent))
print("case",case,"grid",w,h,"fixed",int(fixed.sum()),"shader bytes",(root/"harmonic.effect").stat().st_size,flush=True)
(root/"blank.effect").write_text("""uniform float4x4 ViewProj;
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 PS(VertData v):TARGET{return float4(.17+v.uv.x*.1,.25+v.uv.y*.1,.36,1);}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=PS(v);}}
""")
print("CPU reference",stats,flush=True)
PY
probe=verify-diffusion-gpu
args=("$case_name")
if [[ -n "${HS_HARMONIC_BENCH_SIZE:-}" ]]; then
 [[ "$case_name" == texture ]] || { echo "Timing requires the texture fixture" >&2; exit 2; }
 case "$HS_HARMONIC_BENCH_SIZE" in
  1080p) args=(1920 1080);;
  2160p) args=(3840 2160);;
  *) echo "Expected 1080p or 2160p" >&2; exit 2;;
 esac
 probe=benchmark-diffusion-gpu
fi
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/$probe.cpp" -o "$w/probe" $(pkg-config --libs libobs)
if [[ "${HS_PROBE_CURRENT_DISPLAY:-0}" == 1 ]]; then
 HOME="$w/home" XDG_CONFIG_HOME="$w/home" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" timeout 90 "$w/probe" "$module" "$w/data" "$fixture" "${args[@]}"
else
 HOME="$w/home" XDG_CONFIG_HOME="$w/home" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 90 "$w/probe" "$module" "$w/data" "$fixture" "${args[@]}"
fi
