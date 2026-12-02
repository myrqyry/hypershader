#!/usr/bin/env bash
# Actual CUDA U2Net + hypershader smoke. No downloads, no installation.
set -euo pipefail
if [[ $# != 5 ]]; then
    echo "Usage: $0 SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA U2NET_MODEL" >&2
    exit 2
fi
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-matte-gpu.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-sight-matte-gpu-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
shader="$repo/data/shaders/tests/sight_matte_gpu_probe.effect"
if [[ "${SIGHT_TEST_MATTE_GEOMETRY:-0}" == 1 ]]; then
    export SIGHT_TEST_MATTE_LEGACY=1
    shader="$repo/data/shaders/tests/sight_matte_pipeline_probe.effect"
fi
if [[ "${SIGHT_TEST_MATTE_NATIVE:-0}" == 1 ]]; then
    timeout 60 "$work/probe" "$@" "$shader"
else
    xvfb-run -a timeout 60 "$work/probe" "$@" "$shader"
fi
