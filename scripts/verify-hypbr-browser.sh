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
 if(hs_input_resolution0.x==1542&&hs_input_resolution0.y==514&&hs_input0.Sample(pointClamp,float2(.2,.2)).r>0)
  return float4(.75,.25,0,1);
 return float4(.1,0,0,1);
}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
SHADER
g++ -std=c++17 -fPIC -O2 -I"$repo/src" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/test-hypbr-manifest.cpp" -o "$work/unit" $(pkg-config --libs Qt6Widgets)
"$work/unit" "$work/data/materials/classic_red_brick"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/verify-hypbr-browser-obs.cpp" -o "$work/probe" $(pkg-config --libs Qt6Widgets libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 35 "$work/probe" "$module" "$work/data") >"$work/ui.log" 2>&1 || status=$?
grep '^HYPBR_UI' "$work/ui.log" || true
if [[ "$status" != 0 ]];then tail -50 "$work/ui.log";exit "$status";fi
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-baked-pbr-obs.cpp" -o "$work/pbr" $(pkg-config --libs libobs)
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a "$work/pbr" "$data/shaders/root/filter.sight_baked_pbr.effect" "$data/stdlib/semantic_regions.glsl" "$data/materials/classic_red_brick/atlas.png"
