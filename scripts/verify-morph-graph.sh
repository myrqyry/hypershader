#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-morph-graph.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders/root" "$work/home"
cp -a "$data/stdlib" "$data/locale" "$work/data/"
cat > "$work/data/shaders/root/morph.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.2
uniform texture2d hs_buffer_a;
uniform texture2d hs_buffer_a_previous;
uniform texture2d hs_buffer_b;
uniform texture2d hs_buffer_b_previous;
sampler_state smp { Filter=Point; AddressU=Clamp; AddressV=Clamp; };
struct VertData { float4 pos:POSITION; float2 uv:TEXCOORD0; };
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 A(VertData v):TARGET{return float4(amount,0,0,1);}
float4 B(VertData v):TARGET{return float4(hs_buffer_a.Sample(smp,v.uv).r,amount,0,1);}
float4 Final(VertData v):TARGET{return float4(hs_buffer_b.Sample(smp,v.uv).rg,amount,1);}
technique BufferA {pass {vertex_shader=VS(v);pixel_shader=A(v);}}
technique BufferB {pass {vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw {pass {vertex_shader=VS(v);pixel_shader=Final(v);}}
SHADER
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-morph-graph.cpp" -o "$work/test" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" xvfb-run -a timeout 20 "$work/test" "$module" "$work/data") >"$work/result.log" 2>&1 || status=$?
grep -E '^MORPH_GRAPH|Loaded shader:|Shader load failed' "$work/result.log" || tail -40 "$work/result.log"
exit "$status"
