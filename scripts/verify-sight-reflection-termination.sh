#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-reflection-termination-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
reference=cf44439
candidate="$work/termination.glsl"
git -C "$repo" show 1ebf452:data/stdlib/sight_reflection.glsl > "$candidate"
for arg in "$@"; do
    if [[ "$arg" == refinement ]]; then
        reference=1ebf452
        candidate="$repo/data/stdlib/sight_reflection.glsl"
    fi
done
git -C "$repo" show "$reference:data/stdlib/sight_reflection.glsl" > "$work/reference.glsl"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-sight-reflection-termination.cpp" -o "$work/probe" $(pkg-config --libs libobs)
args=("$repo/data/shaders/root/filter.sight_temporal_reflections.effect" "$candidate" "$work/reference.glsl" "$@")
if [[ ${SIGHT_TEST_HARDWARE_GL:-0} == 1 ]]; then
    : "${DISPLAY:?Hardware qualification needs an existing X display}"
    mkdir "$work/home"
    (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" env -u LIBGL_ALWAYS_SOFTWARE timeout 60 "$work/probe" "${args[@]}")
else
    LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 60 "$work/probe" "${args[@]}"
fi
