#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-subject-motion-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$work/data/"
cat > "$work/data/shaders/tests/subject.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform float2 hs_sight_subject_velocity;
uniform float hs_sight_subject_scale_delta;
uniform float hs_sight_subject_motion_valid;
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 Shade(VertData v):TARGET{
 if(v.uv.x<.25)return float4(hs_sight_subject_motion_valid,0,0,1);
 return float4(.5+.5*float3(hs_sight_subject_velocity,hs_sight_subject_scale_delta),1);
}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
SHADER
python3 - "$work/data/shaders/tests" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=(p/'subject.effect').read_text()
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
(p/'subject_graph.effect').write_text(s)
PY
cc -std=c17 -Wall -Wextra -Werror -fsanitize=undefined -I"$repo/src" "$repo/scripts/test-subject-motion.c" -lm -o "$work/unit"
"$work/unit"
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-subject-motion-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for lane in filter graph legacy;do
 if [[ "$lane" == legacy ]];then export HS_SUBJECT_LEGACY=1;fi
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$work/data" "$lane") >"$work/$lane.log" 2>&1 || status=$?
 grep '^SUBJECT_MOTION_OBS' "$work/$lane.log" || true
 if [[ "$status" != 0 ]];then tail -30 "$work/$lane.log";exit "$status";fi
done


if [[ -n "${SIGHT_MODULE:-}" && -n "${SIGHT_DATA:-}" && -n "${SIGHT_CUTOUT_MODEL:-}" && -n "${SIGHT_CUTOUT_IMAGE:-}" && -n "${SIGHT_IMAGE_SOURCE_MODULE:-}" && -n "${SIGHT_IMAGE_SOURCE_DATA:-}" ]];then
 python3 - "$SIGHT_CUTOUT_IMAGE" "$work/shifted.png" <<'PYCODE'
from PIL import Image
import sys
im=Image.open(sys.argv[1]).convert("RGB").resize((384,384),Image.Resampling.LANCZOS)
out=Image.new("RGB",(512,512),(0,0,0));out.paste(im,(128,64));out.save(sys.argv[2])
PYCODE
 g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-subject-motion-real.cpp" -o "$work/real" $(pkg-config --libs libobs)
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 55 "$work/real" "$SIGHT_MODULE" "$SIGHT_DATA" "$module" "$work/data" "$SIGHT_IMAGE_SOURCE_MODULE" "$SIGHT_IMAGE_SOURCE_DATA" "$SIGHT_CUTOUT_MODEL" "$SIGHT_CUTOUT_IMAGE" "$work/shifted.png") >"$work/real.log" 2>&1 || status=$?
 grep '^SUBJECT_MOTION_REAL' "$work/real.log" || true
 if [[ "$status" != 0 ]];then tail -50 "$work/real.log";exit "$status";fi
fi
