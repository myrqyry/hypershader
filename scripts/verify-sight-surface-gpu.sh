#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")";data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-surface-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$work/home" "$work/data/shaders/tests"
cp -a "$data/stdlib" "$data/effects" "$work/data/"
cat > "$work/data/shaders/tests/surface.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform texture2d hs_sight_surface_uv;
uniform float hs_sight_surface_present;
sampler_state pointClamp{Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData{float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 Shade(VertData v):TARGET{
 if(v.uv.x<.25)return float4(hs_sight_surface_present,0,0,1);
 float3 f=hs_sight_surface_present>.5?hs_sight_surface_uv.Sample(pointClamp,v.uv).rgb:float3(0,0,0);
 return float4(.5+4*f.xy,f.z,1);
}
technique Draw{pass{vertex_shader=VS(v);pixel_shader=Shade(v);}}
SHADER
python3 - "$work/data/shaders/tests" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=(p/'surface.effect').read_text()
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
(p/'surface_graph.effect').write_text(s)
PY
cc -std=c17 -Wall -Wextra -Werror -fsanitize=undefined -I"$repo/src" "$repo/scripts/verify-sight-surface-gpu.c" -I"$(pkg-config --variable=includedir libobs)/obs" $(pkg-config --libs libobs) -lm -o "$work/unit"
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a "$work/unit" "$work/data/effects/sight_surface_advection.effect"
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-surface-native.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for lane in filter graph legacy;do
 if [[ "$lane" == legacy ]];then export HS_SURFACE_LEGACY=1;fi
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$work/data" "$lane") >"$work/$lane.log" 2>&1 || status=$?
 grep '^SURFACE_NATIVE' "$work/$lane.log" || true
 if [[ "$status" != 0 ]];then tail -30 "$work/$lane.log";exit "$status";fi
done

# Optional real Sight optical-flow provider; no models or downloads.
if [[ -n "${SIGHT_MODULE:-}" && -n "${SIGHT_DATA:-}" && -n "${SIGHT_IMAGE_SOURCE_MODULE:-}" && -n "${SIGHT_IMAGE_SOURCE_DATA:-}" ]];then
 python3 - "$work" <<'PYCODE'
from pathlib import Path
from PIL import Image
import random,sys
w,h=320,180
rng=random.Random(42)
noise=[rng.randrange(256) for _ in range(w*h)]
def at(x,y):return noise[min(h-1,max(0,y))*w+min(w-1,max(0,x))]
a=bytes(sum(at(x+i,y+j) for i in range(-1,2) for j in range(-1,2))//9 for y in range(h) for x in range(w))
b=bytes(a[min(h-1,y+3)*w+max(0,x-5)] for y in range(h) for x in range(w))
for name,px in (("a.png",a),("b.png",b)):Image.frombytes("L",(w,h),px).convert("RGB").save(Path(sys.argv[1])/name)
PYCODE
 g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-sight-surface-real.cpp" -o "$work/real" $(pkg-config --libs libobs)
 status=0
 (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/real" "$SIGHT_MODULE" "$SIGHT_DATA" "$module" "$work/data" "$SIGHT_IMAGE_SOURCE_MODULE" "$SIGHT_IMAGE_SOURCE_DATA" "$work/a.png" "$work/b.png") >"$work/real.log" 2>&1 || status=$?
 grep '^SURFACE_REAL' "$work/real.log" || true
 if [[ "$status" != 0 ]];then tail -50 "$work/real.log";exit "$status";fi
fi
