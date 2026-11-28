#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-hypbr-browser.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
cp -a "$data" "$work/data"
mkdir -p "$work/data/shaders/tests"
cat > "$work/data/shaders/tests/material_input_probe.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d hs_input0;
uniform float4 hs_input_resolution0;
sampler_state pointClamp{Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 Shade(VertData v):TARGET{
 if(hs_input_resolution0.x==1542&&(hs_input_resolution0.y==514||hs_input_resolution0.y==1542)&&hs_input0.Sample(pointClamp,float2(.2,.2)).r>0)
  return float4(.75,.25,0,1);
 return float4(.1,0,0,1);
}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
SHADER
# Test-only valid bundles with distinct source maps and verified gutters.
python3 - "$work/data/materials" <<'PYCODE'
from pathlib import Path
from PIL import Image
import json,hashlib,shutil,sys
root=Path(sys.argv[1]);base=root/"classic_red_brick"
for name,color in [("z_test_blue",(0,0,255)),("z_test_green",(0,255,0))]:
    target=root/name;shutil.copytree(base,target)
    receipt=json.loads((target/"material.json").read_text())
    receipt["recipe"]["id"]=name
    Image.new("RGB",(512,512),color).save(target/"albedo_delit.png")
    receipt["maps"]["albedo_delit.png"]=hashlib.sha256((target/"albedo_delit.png").read_bytes()).hexdigest()
    (target/"material.json").write_text(json.dumps(receipt))
    atlas=Image.open(base/"atlas.png").convert("RGB");atlas.paste(color,(0,0,514,514));atlas.save(target/"atlas.png")
PYCODE
g++ -std=c++17 -fPIC -O2 -I"$repo/src" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/test-hypbr-multi.cpp" -o "$work/multi" $(pkg-config --libs Qt6Widgets)
"$work/multi" "$work/data/materials/classic_red_brick/material.json"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/test-hypbr-manifest.cpp" -o "$work/unit" $(pkg-config --libs Qt6Widgets)
"$work/unit" "$work/data/materials/classic_red_brick"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/verify-hypbr-browser-obs.cpp" -o "$work/probe" $(pkg-config --libs Qt6Widgets libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 50 "$work/probe" "$module" "$work/data") >"$work/ui.log" 2>&1 || status=$?
grep '^HYPBR_UI' "$work/ui.log" || true
if [[ "$status" != 0 ]];then tail -50 "$work/ui.log";exit "$status";fi
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-baked-pbr-obs.cpp" -o "$work/pbr" $(pkg-config --libs libobs)
python3 - "$work" <<'PYCODE'
from PIL import Image
from pathlib import Path
import sys
root=Path(sys.argv[1])
for n in (514,1026):
    atlas=Image.new("RGB",(3*n,3*n))
    for j,c in enumerate([(255,0,0),(0,255,0),(0,0,255)]):
        for i,col in enumerate([c,[(128,128,255),(190,100,230),(80,180,230)][j],[(255,128,0),(190,220,30),(230,40,200)][j]]):
            atlas.paste(col,(i*n,j*n,(i+1)*n,(j+1)*n))
        atlas.crop((0,j*n,3*n,(j+1)*n)).save(root/f"row-{n}-{j}.png")
    atlas.save(root/f"tri-{n}.png")
PYCODE
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a "$work/pbr" "$data/shaders/root/filter.sight_baked_pbr.effect" "$data/stdlib/semantic_regions.glsl" "$data/materials/classic_red_brick/atlas.png" "$work/tri-514.png" "$work/row-514-0.png" "$work/row-514-1.png" "$work/row-514-2.png"
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a "$work/pbr" "$data/shaders/root/filter.sight_baked_pbr.effect" "$data/stdlib/semantic_regions.glsl" "$data/materials/classic_red_brick/atlas.png" "$work/tri-1026.png" "$work/row-1026-0.png" "$work/row-1026-1.png" "$work/row-1026-2.png"
