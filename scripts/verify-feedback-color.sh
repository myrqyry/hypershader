#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-feedback-color-XXXXXX)"
trap 'rm -rf "$work"' EXIT
cp -a --reflink=auto "$data" "$work/data"
data="$work/data"
fixture="$data/shaders/tests/feedback-color.effect"
cat > "$fixture" <<'EFFECT'
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture2d hs_history;
sampler_state s { Filter=Point; AddressU=Clamp; AddressV=Clamp; };
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){VertData o; o.pos=mul(float4(v.pos.xyz,1.0),ViewProj);o.uv=v.uv;return o;}
float4 PS(VertData v):TARGET {
 float4 a=image.Sample(s,v.uv);float4 h=hs_history.Sample(s,v.uv);
 return float4(h.r,a.g*0.5,a.b,a.a);
}
technique Draw {pass {vertex_shader=VS(v);pixel_shader=PS(v);}}
EFFECT
if [[ "${HS_FEEDBACK_ASSOCIATED:-0}" == 1 ]]; then
  sed -i 's/uniform texture2d hs_history;/uniform texture2d hs_history; uniform float hs_history_associated;/' "$fixture"
  sed -i 's/float4(h.r,a.g/float4(h.r*hs_history_associated,a.g/' "$fixture"
else
  unset HS_FEEDBACK_ASSOCIATED
fi
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-feedback-color.cpp" -o "$work/test" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$HOME" "$XDG_CONFIG_HOME"
if [[ "${HS_SCOPE_HARDWARE:-0}" == 1 ]]; then
 timeout 45 "$work/test" "$module" "$data" "$fixture"
else
 xvfb-run -a timeout 45 "$work/test" "$module" "$data" "$fixture"
fi
