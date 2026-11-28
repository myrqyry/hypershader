#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-dual-fft.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/bass.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float audio_bass_sub;
uniform float audio_bass_low;
uniform float audio_bass_mid;
uniform float audio_bass_upper;
uniform float audio_bass_detail_valid;
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 if(fragCoord.y<hs_resolution.y*.5)fragColor=float4(audio_bass_sub,audio_bass_low,audio_bass_mid,1.);
 else fragColor=float4(audio_bass_upper,audio_bass_detail_valid,audio_peak,1.);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
if [[ "${HS_TEST_METADATA_ONLY:-0}" == 1 ]];then
 python3 - "$work/data/shaders/tests/bass.effect" <<'PYCODE'
import sys
from pathlib import Path
p=Path(sys.argv[1]);s=p.read_text()
for key in ("bass_sub","bass_low","bass_mid","bass_upper","bass_detail_valid"):
 name="audio_"+key
 s=s.replace("uniform float "+name+";", "uniform float metric_"+key+'; // @audio "'+key+'" @smooth 0 @gain 1')
 s=s.replace(name,"metric_"+key)
p.write_text(s)
PYCODE
fi
if [[ "${HS_TEST_BASS_GRAPH:-0}" == 1 ]];then
cat > "$work/data/shaders/tests/bass.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d hs_buffer_a;
uniform texture2d hs_buffer_a_previous;
uniform texture2d hs_buffer_b;
uniform texture2d hs_buffer_b_previous;
uniform float audio_bass_sub;
uniform float audio_bass_low;
uniform float audio_bass_mid;
uniform float audio_bass_upper;
uniform float audio_bass_detail_valid;
uniform float audio_peak;
sampler_state smp {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 A(VertData v):TARGET{return float4(audio_bass_sub,audio_bass_low,audio_bass_mid,1.);}
float4 B(VertData v):TARGET{return float4(hs_buffer_a.Sample(smp,v.uv).rgb,audio_bass_upper);}
float4 Final(VertData v):TARGET{
 float4 b=hs_buffer_b.Sample(smp,v.uv);
 if(v.uv.y<.5)return float4(b.rgb,1.);
 return float4(b.a,audio_bass_detail_valid,audio_peak,1.);
}
technique BufferA{pass{vertex_shader=VS(v);pixel_shader=A(v);}}
technique BufferB{pass{vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Final(v);}}
SHADER
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-beat-onsets.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 35 "$work/probe" "$module" "$work/data" "$work/data/shaders/tests/bass.effect" bass) >"$work/result.log" 2>&1 || status=$?
grep '^BASS_' "$work/result.log" || true
if [[ "$status" != 0 ]];then tail -40 "$work/result.log";fi
exit "$status"
