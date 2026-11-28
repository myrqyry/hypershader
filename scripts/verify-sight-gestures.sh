#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-gesture-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/gesture.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform int hs_sight_gesture_active;
uniform int hs_sight_gesture_entered;
uniform int hs_sight_gesture_released;
uniform float hs_sight_gesture_valid;
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 Shade(VertData v):TARGET{if(v.uv.x<.25)return float4(hs_sight_gesture_valid,0,0,1);return float4(float3(hs_sight_gesture_active,hs_sight_gesture_entered,hs_sight_gesture_released)/255.*hs_sight_gesture_valid,1.);}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
SHADER
python3 - "$work/data/shaders/tests" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=(p/'gesture.effect').read_text()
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
(p/'gesture_graph.effect').write_text(s)
PY
cc -std=c17 -Wall -Wextra -Werror -fsanitize=undefined -I"$repo/src" "$repo/scripts/test-sight-gestures.c" -lm -o "$work/unit"
"$work/unit"
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-gestures-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for lane in source filter graph;do
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$work/data" "$lane") >"$work/$lane.log" 2>&1 || status=$?
 grep '^GESTURE_OBS' "$work/$lane.log" || true
 if [[ "$status" != 0 ]];then tail -30 "$work/$lane.log";exit "$status";fi
done

# Optional installed Sight + real Gesture Recognizer test. All paths are
# caller-supplied; the test never downloads or installs a model.
if [[ -n "${SIGHT_MODULE:-}" && -n "${SIGHT_DATA:-}" && -n "${SIGHT_GESTURE_MODEL:-}" && -n "${SIGHT_MEDIAPIPE_LIB:-}" && -n "${SIGHT_GESTURE_TEST_IMAGE:-}" && -n "${SIGHT_IMAGE_SOURCE_MODULE:-}" && -n "${SIGHT_IMAGE_SOURCE_DATA:-}" ]];then
 python3 - "$work/blank.png" <<'PYCODE'
from PIL import Image
import sys
Image.new("RGB",(512,512),(0,0,0)).save(sys.argv[1])
PYCODE
 g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-gestures-real.cpp" -o "$work/real" $(pkg-config --libs libobs)
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/real" "$SIGHT_MODULE" "$SIGHT_DATA" "$module" "$work/data" "$SIGHT_IMAGE_SOURCE_MODULE" "$SIGHT_IMAGE_SOURCE_DATA" "$SIGHT_GESTURE_MODEL" "$SIGHT_MEDIAPIPE_LIB" "$work/blank.png" "$SIGHT_GESTURE_TEST_IMAGE") >"$work/real.log" 2>&1 || status=$?
 grep '^GESTURE_REAL' "$work/real.log" || true
 if [[ "$status" != 0 ]];then tail -55 "$work/real.log";exit "$status";fi
fi
