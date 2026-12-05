#!/usr/bin/env bash
# Actual model test, requires existing local Sight module and model.
set -euo pipefail
if [[ $# != 5 && $# != 6 ]]; then
    echo "Usage: $0 SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL [SPATIAL_SHADER]" >&2
    exit 2
fi
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-relight-model-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -pthread -I"$inc" -I"$repo/src" "$repo/scripts/verify-sight-relight-model-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
if [[ $# == 5 ]]; then
    xvfb-run -a timeout 60 "$work/probe" "$@" "$repo/data/shaders/root/filter.sight_relight.effect"
else
    args=()
    for arg in "$@"; do args+=("$(realpath "$arg")"); done
    mkdir "$work/home"
    if [[ ${SIGHT_TEST_HARDWARE_GL:-0} == 1 ]]; then
        : "${DISPLAY:?Hardware qualification needs an existing X display}"
        (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" env -u LIBGL_ALWAYS_SOFTWARE timeout 60 "$work/probe" "${args[@]}")
    else
        (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 60 "$work/probe" "${args[@]}")
    fi
fi
