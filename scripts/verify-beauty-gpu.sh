#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d "${HS_BEAUTY_TMPDIR:-/tmp}/hs-beauty.XXXXXX")"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-beauty-gpu.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for mode in porcelain complexion rosewater soft_focus lip_glaze lashline bright_eyes dewdrop studio_light face_sculpt; do
    (cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" MESA_SHADER_CACHE_DISABLE=true xvfb-run -a timeout 25 "$work/probe" "$repo/data/shaders/root/beauty-studio/filter.$mode.effect" "$mode") >"$work/log" 2>&1 || { cat "$work/log"; exit 1; }
    grep '^BEAUTY_GPU' "$work/log"
done
