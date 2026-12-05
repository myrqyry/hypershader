#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-living-sight.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-living-sight.cpp" -o "$work/probe" $(pkg-config --libs libobs)
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 25 "$work/probe" "$repo/data/shaders/root/filter.living_field.effect"
