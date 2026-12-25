#!/usr/bin/env bash
# Native libobs GPU test; does not require or modify the user's OBS session.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
data="$(realpath "${1:-$repo/data}")"
work="$(mktemp -d /tmp/hyper-halation-gpu-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
libdir="$(pkg-config --variable=libdir libobs)"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-optical-halation-gpu.cpp" \
    -o "$work/test-halation" $(pkg-config --libs libobs) -Wl,-rpath,"$libdir"
args=("$work/test-halation" "$data/shaders/root/optical_halation.effect" "$data/shaders/root/source.lookdev_splat_bokeh.effect")
if [[ ${HS_TEST_HARDWARE_GL:-0} == 1 ]]; then
  : "${DISPLAY:?Hardware qualification requires an existing X display}"
  env -u LIBGL_ALWAYS_SOFTWARE "${args[@]}"
else
  LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s '-screen 0 1280x720x24' "${args[@]}"
fi
