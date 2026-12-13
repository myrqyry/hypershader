#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
baseline="$(realpath "${1:?pass the previous native residual effect}")"
candidate="$(realpath "${2:-$repo/data/shaders/root/filter.cel_residual.effect}")"
w="$(mktemp -d)"
trap 'rm -rf "$w"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/benchmark-cel-tensor.cpp" -o "$w/probe" $(pkg-config --libs libobs)
for size in '1280 720' '1920 1080'; do
 HOME="$w" XDG_CONFIG_HOME="$w" timeout 60 "$w/probe" "$baseline" "$candidate" $size >"$w/log" 2>&1 || { cat "$w/log"; exit 1; }
 grep -E 'Loading up OpenGL on adapter|^TENSOR_' "$w/log"
done
