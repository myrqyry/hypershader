#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-soften-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders/tests" "$work/home"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/soften.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @default 0
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,amount,amount,1.);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
cat > "$work/data/shaders/tests/soften_graph.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d hs_buffer_a;
uniform texture2d hs_buffer_a_previous;
uniform texture2d hs_buffer_b;
uniform texture2d hs_buffer_b_previous;
uniform float amount; // @min 0 @max 1 @default 0
sampler_state smp {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 A(VertData v):TARGET{return float4(amount,amount,amount,1);}
float4 B(VertData v):TARGET{return hs_buffer_a.Sample(smp,v.uv);}
float4 Final(VertData v):TARGET{return hs_buffer_b.Sample(smp,v.uv);}
technique BufferA{pass{vertex_shader=VS(v);pixel_shader=A(v);}}
technique BufferB{pass{vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Final(v);}}
SHADER
cat > "$work/data/shaders/tests/soften_feedback.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform texture2d hs_history;
uniform float amount; // @min 0 @max 1 @default 0
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 float4 old=hs_history.Sample(textureSampler,fragCoord/hs_resolution.xy);
 fragColor=float4(amount,saturate(old.g+.05),0,1);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-output-softening.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for lane in source filter graph feedback;do
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$work/data" "$lane") >"$work/$lane.log" 2>&1 || status=$?
 grep '^OUTPUT_SOFTEN' "$work/$lane.log" || true
 if [[ "$status" != 0 ]];then tail -25 "$work/$lane.log";exit "$status";fi
done
