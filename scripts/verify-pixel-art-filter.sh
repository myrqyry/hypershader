#!/usr/bin/env bash
# Load actual hypershader native OBS filter in isolated libobs video graph.
# The module defaults to the locally verified installed binary; no OBS GUI needed.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
installed="$HOME/.config/obs-studio/plugins/hypershader"
default_module="$installed/bin/64bit/hypershader.so"
module="${1:-$default_module}"
plugin_data="${2:-$repo/data}"
shader="${3:-$repo/data/shaders/root/filter.pixel_art.effect}"
test -r "$module" && test -r "$shader"
work="$(mktemp -d /tmp/hyper-pixel-runtime-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
libdir="$(pkg-config --variable=libdir libobs)"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-pixel-art-filter.cpp" \
  -o "$work/real-filter" $(pkg-config --libs libobs) -Wl,-rpath,"$libdir"
mkdir "$work/hypershader"
export LD_LIBRARY_PATH="$installed/bin/64bit:${LD_LIBRARY_PATH:-}"
if [[ "${HS_PROBE_CURRENT_DISPLAY:-0}" == 1 ]]; then
  (cd "$work" && timeout 30 "$work/real-filter" "$module" "$plugin_data" "$shader")
else
  (cd "$work" && xvfb-run -a -s '-screen 0 1280x720x24' timeout 30 "$work/real-filter" "$module" "$plugin_data" "$shader")
fi
