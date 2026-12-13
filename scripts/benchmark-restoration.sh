#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${DISPLAY:?Use an existing suitable hardware X display}"
effect="$(realpath "${1:-$repo/data/shaders/root/stream-restoration/filter.adaptive_restoration.effect}")"
work="$(mktemp -d "${HS_TEST_TMPDIR:-/tmp}/hs-restoration-bench.XXXXXX")"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/benchmark-restoration.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for size in '1280 720' '1920 1080'; do
 (cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" env -u LIBGL_ALWAYS_SOFTWARE timeout 35 "$work/probe" "$effect" $size) >"$work/log" 2>&1 || { cat "$work/log"; exit 1; }
 grep -E 'Loading up OpenGL on adapter|^RESTORATION_GPU' "$work/log"
done
