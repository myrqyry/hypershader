#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
effect="$(realpath "${1:-$repo/data/shaders/root/filter.palette_vote.effect}")"
w="$(mktemp -d)"
trap 'rm -rf "$w"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-palette-vote.cpp" -o "$w/probe" $(pkg-config --libs libobs)
if [[ "${HS_PROBE_CURRENT_DISPLAY:-0}" == 1 ]]; then
 HOME="$w" XDG_CONFIG_HOME="$w" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" timeout 45 "$w/probe" "$effect"
else
 HOME="$w" XDG_CONFIG_HOME="$w" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$w/probe" "$effect"
fi
