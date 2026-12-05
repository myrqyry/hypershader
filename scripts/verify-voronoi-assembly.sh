#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
effect="$data/shaders/root/filter.voronoi_assembly.effect"
test -f "$effect" || { echo 'FAIL: Voronoi Assembly effect missing'; exit 1; }
work="$(mktemp -d /tmp/hs-voronoi-XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-voronoi-assembly.cpp" -o "$work/probe" $(pkg-config --libs libobs)
run_probe() {
    cd "$work/home"
    export HOME="$PWD" XDG_CONFIG_HOME="$PWD"
    if [[ "${HS_ASSEMBLY_HARDWARE:-0}" == 1 ]]; then
        timeout 60 "$work/probe" "$module" "$data" "$effect"
    else
        LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 60 "$work/probe" "$module" "$data" "$effect"
    fi
}
(run_probe) > "$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep -E 'Loading up OpenGL on adapter|^info:.*OpenGL' "$work/log" | head -5 || true
grep '^ASSEMBLY_PASS' "$work/log"
grep -q 'Loaded shader: shaders/root/filter.voronoi_assembly.effect' "$work/log"
