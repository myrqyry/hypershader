#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="${1:-$HOME/.config/obs-studio/plugins/hypershader/bin/64bit/hypershader.so}"
data="$(realpath "${2:-$repo/data}")"
effect="$data/shaders/root/filter.living_field.effect"
test -f "$effect" || { echo 'FAIL: Living Field effect is missing'; exit 1; }
work="$(mktemp -d /tmp/hs-living-field.XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-creative-graph-shaders.cpp" -o "$work/probe" $(pkg-config --libs libobs)
export MESA_SHADER_CACHE_DISABLE=true
export LD_LIBRARY_PATH="$(dirname "$module"):${LD_LIBRARY_PATH:-}"
mkdir "$work/home"
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" xvfb-run -a timeout 40 "$work/probe" "$module" "$data" "$effect" living) >"$work/report" 2>&1 || { tail -65 "$work/report"; exit 1; }
grep 'LIVING_FIELD.*PASS=1' "$work/report"
grep -q 'Loaded shader: shaders/root/filter.living_field.effect' "$work/report"
! grep -Eq 'Shader load failed|set to invalid size|missing pixel shader' "$work/report"
