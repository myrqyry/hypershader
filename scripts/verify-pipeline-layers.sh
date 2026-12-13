#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d "${TMPDIR:-/tmp}/hs-layers-native.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders" "$work/home" "$work/config"
cp -a "$repo/data/locale" "$work/data/"
HS_LAYER_FIXTURE_DIR="$work/data/shaders" node "$repo/scripts/test-pipeline-layers.cjs"
cp "$repo/data/shaders/root/filter.layered_material_sphere.effect" "$work/data/shaders/sphere.effect"
for probe in material pbr-sphere stack-filter; do
 g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pipeline-$probe.cpp" -o "$work/$probe" $(pkg-config --libs libobs)
done
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then runner=(timeout 45); else
 export LIBGL_ALWAYS_SOFTWARE=1
 runner=(xvfb-run -a timeout 45)
fi
"${runner[@]}" "$work/material" "$module" "$work/data" "$work/data/shaders/layer.effect" "$work/data/shaders/layer.rgba" > "$work/material.log" 2>&1 || { tail -90 "$work/material.log"; exit 1; }
grep -E '^info: Loading up OpenGL on adapter|^MATERIAL_COMPARE' "$work/material.log"
"${runner[@]}" "$work/pbr-sphere" "$module" "$work/data" "$work/data/shaders/sphere.effect" > "$work/sphere.log" 2>&1 || { tail -90 "$work/sphere.log"; exit 1; }
grep '^LAYER_CONTROLS_PASS' "$work/sphere.log"
grep '^PBR_SPHERE_PASS' "$work/sphere.log"
"${runner[@]}" "$work/material" "$module" "$work/data" "$work/data/shaders/portable.effect" "$work/data/shaders/portable.rgba" live > "$work/portable.log" 2>&1 || { tail -90 "$work/portable.log"; exit 1; }
grep '^MATERIAL_COMPARE' "$work/portable.log" | sed 's/^MATERIAL_COMPARE/PORTABLE_COMPARE/'
"${runner[@]}" "$work/stack-filter" "$module" "$work/data" "$work/data/shaders/portable-filter.effect" > "$work/filter.log" 2>&1 || { tail -90 "$work/filter.log"; exit 1; }
grep '^STACK_FILTER_PASS' "$work/filter.log"
