#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-latent-gpu.cpp" -o "$work/probe" $(pkg-config --libs libobs)
runner=(xvfb-run -a)
if [[ "${HS_LATENT_CURRENT_DISPLAY:-0}" == 1 ]]; then : "${DISPLAY:?Current display required}"; runner=(); fi
for f in "$repo"/data/shaders/root/*.latent_*.effect; do
 (cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 30 "$work/probe" "$f") >"$work/log" 2>&1 || { cat "$work/log"; exit 1; }
 grep -E 'Loading up OpenGL on adapter|^LATENT_GPU' "$work/log"
done
