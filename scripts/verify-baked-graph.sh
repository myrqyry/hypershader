#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
work="$(mktemp -d /tmp/hs-bake-XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config"
cp -a --reflink=auto "$repo/data" "$work/data"
fixture="$work/data/shaders/tests/baked_pass_graph.effect"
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
