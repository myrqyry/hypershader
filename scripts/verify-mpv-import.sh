#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d "${HS_TEST_SCRATCH:-/tmp}/hs-mpv-import.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config" "$work/data/shaders"
cp -a "$repo/data/locale" "$work/data/"
HS_MPV_FIXTURE="$work/data/shaders/imported.effect" node "$repo/scripts/test-mpv-import.cjs"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-mpv-import.cpp" -o "$work/probe" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config"
export MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then
    runner=(timeout 45)
else
    export LIBGL_ALWAYS_SOFTWARE=1
    runner=(xvfb-run -a timeout 45)
fi
"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/imported.effect" > "$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep '^info: Loading up OpenGL on adapter' "$work/log"
grep '^MPV_NATIVE_PASS' "$work/log"
