#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
work="$(mktemp -d /tmp/hs-bake-XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config"
cp -a --reflink=auto "$repo/data" "$work/data"
fixture="$work/data/shaders/tests/baked_pass_graph.effect"
if [[ "${HS_BAKE_FIXED:-0}" == 1 ]]; then
    python3 - "$fixture" <<'PYFIXED'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
s=s.replace("hs_pass_field_format = 1","hs_pass_field_format = 2").replace("uniform int hs_pass_field_divisor = 2;","uniform int hs_pass_field_width = 37;\nuniform int hs_pass_field_height = 160;\nuniform float3 hs_pass_field_resolution;\nuniform float3 hs_resolution;")
s=s.replace("v.uv.y,-0.5,1.5","v.uv.y,length(hs_resolution.xy-float2(37,160))<0.01?-123.4567:0,65535.0")
s=s.replace("abs(c.b+0.5)<0.01 && abs(c.a-1.5)<0.01","abs(c.b+123.4567)<0.0001 && c.a==65535.0 && length(hs_pass_field_resolution.xy-float2(37,160))<0.01")
p.write_text(s)
PYFIXED
fi
changed="$work/data/shaders/tests/baked_pass_graph_changed.effect"
sed 's/0.2+v.uv.x/0.5+v.uv.x/' "$fixture" > "$changed"
reference="$work/data/shaders/tests/baked_pass_graph_reference.effect"
sed 's/hs_pass_field_bake = 1/hs_pass_field_bake = 0/' "$fixture" > "$reference"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-baked-graph.cpp" -o "$work/test" $(pkg-config --libs libobs)
export MESA_SHADER_CACHE_DISABLE=true
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config"
if [[ "${HS_BAKE_HARDWARE:-0}" == 1 ]]; then
 timeout 45 "$work/test" "$module" "$work/data" "$fixture" "$changed" "$reference"
else
 xvfb-run -a timeout 45 "$work/test" "$module" "$work/data" "$fixture" "$changed" "$reference"
fi
