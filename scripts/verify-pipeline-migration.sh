#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-migrate-pipeline.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders" "$work/home" "$work/config"
cp -a "$repo/data/locale" "$work/data/"
HS_MIGRATION_FIXTURE_DIR="$work/data/shaders" node "$repo/scripts/test-pipeline-migration.cjs"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pipeline-migration.cpp" -o "$work/probe" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then
    runner=(timeout 45)
else
    export LIBGL_ALWAYS_SOFTWARE=1
    runner=(xvfb-run -a timeout 45)
fi
for mode in baked fixed ordered glow; do
    "${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/$mode-original.effect" "$work/data/shaders/$mode-converted.effect" "$mode" >"$work/$mode.log" 2>&1 || { tail -100 "$work/$mode.log"; exit 1; }
    grep '^info: Loading up OpenGL on adapter' "$work/$mode.log"
    grep '^MIGRATION_PASS' "$work/$mode.log"
done
