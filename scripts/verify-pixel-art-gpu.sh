#!/usr/bin/env bash
# Native libobs GPU pixel-art test; does not require or modify the user's OBS session.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hyper-pixel-art-gpu-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
libdir="$(pkg-config --variable=libdir libobs)"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-pixel-art-gpu.cpp" \
    -o "$work/test-pixel-art" $(pkg-config --libs libobs) -Wl,-rpath,"$libdir"
if [[ "${HS_PROBE_CURRENT_DISPLAY:-0}" == 1 ]]; then
  timeout 30 "$work/test-pixel-art" "$repo/data/shaders/root/filter.pixel_art.effect"
else
  xvfb-run -a -s '-screen 0 1280x720x24' timeout 30 "$work/test-pixel-art" "$repo/data/shaders/root/filter.pixel_art.effect"
fi
