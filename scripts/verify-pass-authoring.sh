#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-pass-authoring.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config" "$work/data/shaders"
cp -a "$repo/data/locale" "$work/data/"
HS_PIPELINE_FIXTURE_DIR="$work/data/shaders" node "$repo/scripts/test-pass-authoring.cjs"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-baked-graph.cpp" -o "$work/probe" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config"
export MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then
    runner=(timeout 45)
else
    export LIBGL_ALWAYS_SOFTWARE=1
    runner=(xvfb-run -a timeout 45)
fi
"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/pipeline.effect" "$work/data/shaders/pipeline-changed.effect" "$work/data/shaders/pipeline-reference.effect" > "$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep '^info: Loading up OpenGL on adapter' "$work/log"
grep '^BAKE_PASS' "$work/log"
grep -q 'Named pass graph enabled: 2 passes' "$work/log"

# Render the user-facing example through the actual native filter.
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pass-authoring-example.cpp" -o "$work/example-probe" $(pkg-config --libs libobs)
"${runner[@]}" "$work/example-probe" "$module" "$work/data" "$work/data/shaders/persistent-glow.effect" > "$work/example.log" 2>&1 || { tail -90 "$work/example.log"; exit 1; }
grep '^PIPELINE_EXAMPLE_PASS' "$work/example.log"

# The modular example has the same visual contract as the inline one.
node "$repo/tools/shader-builder/native_cli.cjs" pipeline-compile --root "$repo/tools/shader-builder/examples" < "$repo/tools/shader-builder/examples/modular-glow.pipeline.json" > "$work/data/shaders/modular-glow.effect"
"${runner[@]}" "$work/example-probe" "$module" "$work/data" "$work/data/shaders/modular-glow.effect" > "$work/modular.log" 2>&1 || { tail -90 "$work/modular.log"; exit 1; }
grep '^PIPELINE_EXAMPLE_PASS' "$work/modular.log" | sed 's/^/MODULAR /'
