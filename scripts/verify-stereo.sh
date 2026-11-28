#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-stereo-test.XXXXXX)"
export MESA_SHADER_CACHE_DISABLE=true
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders/root" "$work/data/shaders/tests" "$work/home"
cp -a "$data/stdlib" "$work/data/"
cp "$data/shaders/root/source.stereo_vectorscope.effect" "$work/data/shaders/root/"
cat > "$work/data/shaders/tests/stereo_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform texture2d hs_stereo_pcm;
uniform float audio_stereo_correlation;
uniform float audio_stereo_width;
uniform float audio_stereo_valid;
uniform float alias_correlation; // @audio "stereo_correlation" @smooth 0 @gain 1
uniform float audio_stereo_left;
uniform float audio_stereo_right;
uniform float audio_stereo_balance;
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 float2 uv=fragCoord/hs_resolution.xy;
 if(uv.y<0.5 && uv.x<0.5)fragColor=float4(audio_stereo_correlation*0.5+0.5,audio_stereo_width,audio_stereo_valid,1.);
 else if(uv.y<0.5)fragColor=float4(alias_correlation*0.5+0.5,audio_stereo_left,audio_stereo_right,1.);
 else fragColor=float4(hs_stereo_pcm.Sample(textureSampler,float2(uv.x,0.5)).rg,0.,1.);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
cat > "$work/data/shaders/tests/stereo_graph.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d hs_stereo_pcm;
uniform texture2d hs_buffer_a;
uniform texture2d hs_buffer_a_previous;
uniform texture2d hs_buffer_b;
uniform texture2d hs_buffer_b_previous;
uniform float audio_stereo_valid;
uniform float audio_stereo_width;
uniform float audio_stereo_correlation;
sampler_state smp { Filter=Point; AddressU=Clamp; AddressV=Clamp; };
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 A(VertData v):TARGET{return float4(hs_stereo_pcm.Sample(smp,float2(v.uv.x,.5)).r,audio_stereo_valid,0,1);}
float4 B(VertData v):TARGET{return float4(hs_buffer_a.Sample(smp,v.uv).r,hs_stereo_pcm.Sample(smp,float2(v.uv.x,.5)).g,hs_buffer_a.Sample(smp,v.uv).g*audio_stereo_valid,1);}
float4 Final(VertData v):TARGET{float4 pair=hs_buffer_b.Sample(smp,v.uv);return float4(pair.rg,pair.b*audio_stereo_width*audio_stereo_valid*saturate(-audio_stereo_correlation),1);}
technique BufferA {pass {vertex_shader=VS(v);pixel_shader=A(v);}}
technique BufferB {pass {vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw {pass {vertex_shader=VS(v);pixel_shader=Final(v);}}
SHADER
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-stereo.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 40 "$work/probe" "$module" "$work/data") >"$work/result.log" 2>&1 || status=$?
grep '^STEREO_' "$work/result.log" || true
if [[ "$status" != 0 ]];then grep -E "stereo_graph|Shader load|error:|graph|Failed|STEREO_" "$work/result.log" | tail -80; tail -45 "$work/result.log";fi
exit "$status"
