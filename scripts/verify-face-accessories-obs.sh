#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-face-accessories.XXXXXX)"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-face-accessories-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
(cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true xvfb-run -a timeout 30 "$work/probe" "$repo/data/shaders/root/face-art/filter.face_accessories.effect") >"$work/log" 2>&1 || { tail -60 "$work/log"; exit 1; }
grep 'FACE_ACCESSORIES .*PASS=1' "$work/log"
