#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-pbr-native.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders" "$work/home" "$work/config"
cp -a "$repo/data/locale" "$work/data/"
HS_PBR_FIXTURE_DIR="$work/data/shaders" node "$repo/scripts/test-pipeline-pbr.cjs"
node "$repo/tools/shader-builder/native_cli.cjs" pipeline-compile --root "$repo/tools/shader-builder/examples" < "$repo/tools/shader-builder/examples/pbr-sphere.pipeline.json" > "$work/data/shaders/pbr-sphere.effect"
for probe in material pbr-sphere; do
 g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pipeline-$probe.cpp" -o "$work/$probe" $(pkg-config --libs libobs)
done
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then runner=(timeout 45); else
 export LIBGL_ALWAYS_SOFTWARE=1
 runner=(xvfb-run -a timeout 45)
fi
"${runner[@]}" "$work/material" "$module" "$work/data" "$work/data/shaders/pbr.effect" "$work/data/shaders/pbr.rgba" > "$work/material.log" 2>&1 || { tail -90 "$work/material.log"; exit 1; }
grep '^info: Loading up OpenGL on adapter' "$work/material.log"
grep '^MATERIAL_COMPARE' "$work/material.log" | sed 's/^MATERIAL_COMPARE/PBR_COMPARE/'
"${runner[@]}" "$work/pbr-sphere" "$module" "$work/data" "$work/data/shaders/pbr-sphere.effect" > "$work/sphere.log" 2>&1 || { tail -90 "$work/sphere.log"; exit 1; }
grep '^PBR_SPHERE_PASS' "$work/sphere.log"
