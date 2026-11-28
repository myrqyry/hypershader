#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-spectral-pcm.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/spectral_pcm.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float audio_spectral_centroid_hz;
uniform float audio_spectral_rolloff_hz;
uniform float audio_spectral_valid;
uniform float audio_pitch_hz;
uniform float audio_pitch_valid;
uniform float alias_pitch; // @audio "pitch_hz" @smooth 0 @gain 1
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
 if(fragCoord.y<hs_resolution.y*.5)fragColor=float4(audio_spectral_centroid_hz/8000.,audio_spectral_rolloff_hz/8000.,audio_pitch_hz/500.,1.);
 else fragColor=float4(audio_spectral_valid,audio_pitch_valid,alias_pitch/500.,1.);
}
HYPERSHADER_PIXEL_WRAPPER
SHADER
if [[ "${HS_TEST_METADATA_ONLY:-0}" == 1 ]];then
 # Remove direct descriptor uniform declarations and supply exactly the
 # same values through metadata aliases. This independently tests demand.
 python3 - "$work/data/shaders/tests/spectral_pcm.effect" <<'PYCODE'
import sys
from pathlib import Path
p=Path(sys.argv[1]);s=p.read_text()
for key in ("spectral_centroid_hz","spectral_rolloff_hz","spectral_valid","pitch_hz","pitch_valid"):
 name="audio_"+key
 s=s.replace("uniform float "+name+";", "uniform float metric_"+key+'; // @audio "'+key+'" @smooth 0 @gain 1')
 s=s.replace(name,"metric_"+key)
p.write_text(s)
PYCODE
fi
if [[ "${HS_TEST_SPECTRAL_GRAPH:-0}" == 1 ]];then
cat > "$work/data/shaders/tests/spectral_pcm.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d hs_buffer_a;
uniform texture2d hs_buffer_a_previous;
uniform texture2d hs_buffer_b;
uniform texture2d hs_buffer_b_previous;
uniform float audio_spectral_centroid_hz;
uniform float audio_spectral_rolloff_hz;
uniform float audio_spectral_valid;
uniform float audio_pitch_hz;
uniform float audio_pitch_valid;
uniform float alias_pitch; // @audio "pitch_hz" @smooth 0 @gain 1
sampler_state smp {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 A(VertData v):TARGET{return float4(audio_spectral_centroid_hz/8000.,audio_spectral_rolloff_hz/8000.,audio_spectral_valid,1.);}
float4 B(VertData v):TARGET{float4 a=hs_buffer_a.Sample(smp,v.uv);return float4(a.rg,a.b*audio_pitch_valid,audio_pitch_hz/500.);}
float4 Final(VertData v):TARGET{
 float4 b=hs_buffer_b.Sample(smp,v.uv);
 if(v.uv.y<.5)return float4(b.rg,b.a,1.);
 return float4(audio_spectral_valid,b.b,alias_pitch/500.,1.);
}
technique BufferA{pass{vertex_shader=VS(v);pixel_shader=A(v);}}
technique BufferB{pass{vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Final(v);}}
SHADER
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-beat-onsets.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 35 "$work/probe" "$module" "$work/data" "$work/data/shaders/tests/spectral_pcm.effect" spectral) >"$work/result.log" 2>&1 || status=$?
grep '^SPECTRAL_' "$work/result.log" || true
if [[ "$status" != 0 ]];then tail -40 "$work/result.log";fi
exit "$status"
