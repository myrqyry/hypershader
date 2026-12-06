#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
width="${2:-1280}"
height="${3:-720}"
data="$repo/data"
effect="$data/shaders/root/filter.voronoi_assembly.effect"
work="$(mktemp -d /tmp/hs-voronoi-bench-XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/benchmark-voronoi-assembly.cpp" -o "$work/probe" $(pkg-config --libs libobs)
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" timeout 90 "$work/probe" "$module" "$data" "$effect" "$width" "$height") > "$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep -E '^info: Loading up OpenGL on adapter|^ASSEMBLY_GPU' "$work/log"
test "$(grep -c '^ASSEMBLY_GPU' "$work/log")" = 5
