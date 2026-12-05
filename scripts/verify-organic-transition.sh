#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
test -f "$data/shaders/root/vfx-lab/transition.vfx_organic_dissolve.effect" || { echo "ORGANIC_FAIL missing effect"; exit 1; }
work="$(mktemp -d /tmp/hs-transition-graph-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-organic-transition.cpp" -o "$work/test" $(pkg-config --libs libobs)
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/test" "$module" "$data") >"$work/log" 2>&1 || { tail -45 "$work/log";exit 1; }
grep '^ORGANIC_' "$work/log"
