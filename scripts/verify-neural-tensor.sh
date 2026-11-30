#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
hs="$(realpath "$1")"; sight="$(realpath "$2")"; sightData="$(realpath "$3")"
work="$(mktemp -d /tmp/hs-neural-tensor.XXXXXX)"
echo "Evidence: $work"
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/test-neural-tensor.cpp" -o "$work/unit" -lobs
"$work/unit"
qtflags=();qtlibs=()
if [[ "${HYPER_NEURAL_QT:-0}" == 1 ]];then
 read -r -a qtflags <<< "$(pkg-config --cflags Qt6Widgets)"
 read -r -a qtlibs <<< "$(pkg-config --libs Qt6Widgets)"
 qtflags+=(-fPIC -DHS_NEURAL_QT)
fi
g++ -std=c++17 -O2 "${qtflags[@]}" -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-neural-tensor-obs.cpp" -o "$work/probe" -lobs -pthread "${qtlibs[@]}"
cp -a "$repo/data" "$work/data"
mkdir -p "$work/data/shaders/tests" "$work/home"
cat > "$work/data/shaders/tests/neural_tensor_probe.effect" <<'FX'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.15
uniform float density; // @min 0 @max 1 @step 0.01 @default 0.1
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,density,frac(fragCoord.x*.013),1);}
HYPERSHADER_PIXEL_WRAPPER
FX
cat > "$work/data/shaders/tests/neural_texture_probe.effect" <<'FX'
#include "../../stdlib/hypershader_standard.glsl"
#include "../../stdlib/sd_latent.glsl"
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){
    if(hs_sd_latent_present<.5){fragColor=float4(0,0,0,1);return;}
    float4 v=hs_sd_latent.Load(int3(3,5,0));
    fragColor=float4(saturate(.5+v.r/16),saturate(.5+v.g/16),.96+.03*frac(fragCoord.x*.013),1);
}
HYPERSHADER_PIXEL_WRAPPER
FX
cat > "$work/data/shaders/tests/neural_texture_graph.effect" <<'FX'
uniform float4x4 ViewProj;
#include "../../stdlib/sd_latent.glsl"
uniform texture2d hs_pass_a;
uniform int hs_pass_a_order=0;
uniform int hs_pass_a_transient=1;
uniform texture2d hs_pass_b;
uniform int hs_pass_b_order=1;
uniform int hs_pass_b_transient=1;
sampler_state gridPoint {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 A(VertData v):TARGET {
 if(hs_sd_latent_present<.5)return float4(0,0,0,1);
 float4 f=hs_sd_latent.Load(int3(3,5,0));
 return float4(saturate(.5+f.r/16),0,.96+.03*frac(v.uv.x*7),1);
}
float4 B(VertData v):TARGET {
 if(hs_sd_latent_present<.5)return float4(0,0,0,1);
 float4 f=hs_sd_latent.Load(int3(3,5,0));
 return float4(hs_pass_a.Sample(gridPoint,v.uv).r,saturate(.5+f.g/16),.98,1);
}
float4 Final(VertData v):TARGET {
 if(hs_sd_latent_present<.5||hs_sd_latent_resolution.x!=32||hs_sd_latent_resolution.y!=16)return float4(0,0,0,1);
 return hs_pass_b.Sample(gridPoint,v.uv);
}
technique Pass_a {pass {vertex_shader=VS(v);pixel_shader=A(v);}}
technique Pass_b {pass {vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw {pass {vertex_shader=VS(v);pixel_shader=Final(v);}}
FX
runner=(xvfb-run -a)
if [[ "${HYPER_NEURAL_DIRECT:-0}" == 1 ]];then runner=();fi
(cd "$work/home"; HOME="$PWD" XDG_CONFIG_HOME="$PWD" "${runner[@]}" timeout 120 "$work/probe" "$sight" "$sightData" "$hs" "$work/data") >"$work/result.log" 2>&1 || { tail -45 "$work/result.log";exit 1; }
if grep -Eq "device_draw .GL. failed|Error compiling shader|No vertex shader specified" "$work/result.log";then tail -35 "$work/result.log";exit 1;fi
grep -E '^(SD_)?NEURAL_(SHADER |UI |ACTIVE |ZERO )|^SD_TEXTURE_SHADER ' "$work/result.log"
