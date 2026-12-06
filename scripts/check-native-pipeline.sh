#!/usr/bin/env bash
# Offline, isolated native compile check. JSON receipt on stdout.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
source="$(realpath "${1:?pipeline.json}")"
work="$(mktemp -d /tmp/hs-native-pipeline.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-shader-builder-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
mode=software
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then mode=hardware; fi
node "$repo/tools/shader-builder/pipeline_native_check.cjs" "$source" "$work" "$work/probe" "$mode"
