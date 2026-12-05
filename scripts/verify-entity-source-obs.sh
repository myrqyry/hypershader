#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?pass a built hypershader.so}")"
work="$(mktemp -d /tmp/hs-entity-source-XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders/tests" "$work/home"
cp -r "$repo/data/locale" "$work/data/"
cat > "$work/data/shaders/tests/entity-probe.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d entityTexture;
uniform int entityCount;
sampler_state entitySampler { Filter=Point; AddressU=Clamp; AddressV=Clamp; };
struct VertData { float4 pos:POSITION; float2 uv:TEXCOORD0; };
VertData VSDefault(VertData v) { v.pos=mul(float4(v.pos.xyz,1),ViewProj); return v; }
float4 PSMain(VertData v):TARGET {
 float4 moving=entityTexture.Sample(entitySampler,float2(.015,.5));
 float4 hidden=entityTexture.Sample(entitySampler,float2(.995,.5));
 return float4(moving.x,float(entityCount)/100.,hidden.x<0?1.:0.,1.);
}
technique Draw { pass { vertex_shader=VSDefault(v); pixel_shader=PSMain(v); } }
SHADER
sed 's/hidden.x<0?1.:0./hidden.x<0?.25:0./' "$work/data/shaders/tests/entity-probe.effect" > "$work/data/shaders/tests/entity-reload.effect"
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-entity-source-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$work/data") >"$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep '^ENTITY_SOURCE_GPU' "$work/log"
grep -q 'PASS=1' "$work/log"
