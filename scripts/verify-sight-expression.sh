#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-expression-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/expression.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform float amount; // @min 0 @max 1 @default .1
uniform float smile; // @min 0 @max 1 @default .2
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 Shade(VertData v):TARGET{return float4(amount,smile,0,1);}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
SHADER
python3 - "$work/data/shaders/tests" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=(p/'expression.effect').read_text()
s=s[:s.index('technique Draw')]+'''
uniform texture2d hs_buffer_a;
uniform texture2d hs_buffer_a_previous;
uniform texture2d hs_buffer_b;
uniform texture2d hs_buffer_b_previous;
sampler_state smp {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
float4 B(VertData v):TARGET{return hs_buffer_a.Sample(smp,v.uv);}
float4 Final(VertData v):TARGET{return hs_buffer_b.Sample(smp,v.uv);}
technique BufferA{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
technique BufferB{pass{vertex_shader=VS(v);pixel_shader=B(v);}}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Final(v);}}
'''
(p/'expression_graph.effect').write_text(s)
PY
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-expression-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for lane in source filter graph legacy;do
 if [[ "$lane" == legacy ]];then export HS_EXPR_LEGACY=1;fi
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$work/data" "$lane") >"$work/$lane.log" 2>&1 || status=$?
 grep '^EXPRESSION_OBS' "$work/$lane.log" || true
 if [[ "$status" != 0 ]];then tail -30 "$work/$lane.log";exit "$status";fi
done


if [[ -n "${SIGHT_MODULE:-}" && -n "${SIGHT_DATA:-}" && -n "${SIGHT_FACE_MODEL:-}" && -n "${SIGHT_MEDIAPIPE_LIB:-}" && -n "${SIGHT_FACE_TEST_IMAGE:-}" && -n "${SIGHT_IMAGE_SOURCE_MODULE:-}" && -n "${SIGHT_IMAGE_SOURCE_DATA:-}" ]];then
 g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-expression-real.cpp" -o "$work/real" $(pkg-config --libs libobs)
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 40 "$work/real" "$SIGHT_MODULE" "$SIGHT_DATA" "$module" "$work/data" "$SIGHT_IMAGE_SOURCE_MODULE" "$SIGHT_IMAGE_SOURCE_DATA" "$SIGHT_FACE_MODEL" "$SIGHT_MEDIAPIPE_LIB" "$SIGHT_FACE_TEST_IMAGE") >"$work/real.log" 2>&1 || status=$?
 grep '^EXPRESSION_REAL' "$work/real.log" || true
 if [[ "$status" != 0 ]];then tail -50 "$work/real.log";exit "$status";fi
fi
