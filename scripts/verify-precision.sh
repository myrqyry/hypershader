#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d "${HS_TEST_SCRATCH:-/tmp}/hs-precision.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/data/shaders/root" "$work/data/stdlib"
cp -a "$repo/data/locale" "$work/data/"
if [[ -f "$repo/data/stdlib/precision.glsl" ]]; then cp "$repo/data/stdlib/precision.glsl" "$work/data/stdlib/"; fi
python3 "$repo/scripts/precision-fixture.py" "$work/data/shaders/root/source.precision_oracle.effect" "$work/precision-expected.h"
g++ -std=c++17 -O2 -I"$work" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-precision.cpp" -o "$work/probe" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/home" MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PRECISION_HARDWARE:-0}" == 1 ]]; then runner=(timeout 60);else export LIBGL_ALWAYS_SOFTWARE=1;runner=(xvfb-run -a timeout 60);fi
"${runner[@]}" "$work/probe" "$module" "$work/data" shaders/root/source.precision_oracle.effect >"$work/log" 2>&1 || { tail -80 "$work/log";exit 1; }
grep '^info: Loading up OpenGL on adapter' "$work/log"
grep '^PRECISION_NATIVE_PASS' "$work/log"
if [[ -f "$repo/data/shaders/root/source.precision_mandelbrot.effect" ]]; then
 cp "$repo/data/shaders/root/source.precision_mandelbrot.effect" "$work/data/shaders/root/"
fi
"${runner[@]}" "$work/probe" "$module" "$work/data" shaders/root/source.precision_mandelbrot.effect deep >"$work/deep.log" 2>&1 || { tail -80 "$work/deep.log";exit 1; }
grep '^PRECISION_NATIVE_PASS' "$work/deep.log"

"${runner[@]}" "$work/probe" "$module" "$work/data" shaders/root/source.precision_mandelbrot.effect custom >"$work/custom.log" 2>&1 || { tail -80 "$work/custom.log";exit 1; }
grep '^PRECISION_NATIVE_PASS' "$work/custom.log"
