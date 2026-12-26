#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0
repo="$(cd "$(dirname "$0")/.." && pwd)"
if [[ $# != 9 ]]; then echo "usage: $0 SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA FACE_TASK MEDIAPIPE_RUNTIME EFFECT PORTRAIT_RGBA DECAL_PNG" >&2; exit 2; fi
work="$(mktemp -d /tmp/hs-face-art-sight.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-face-art-sight.cpp" -o "$work/probe" $(pkg-config --libs libobs)
(cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true xvfb-run -a timeout 45 "$work/probe" "$@") >"$work/log" 2>&1 || { tail -100 "$work/log"; exit 1; }
grep 'FACE_ART_SIGHT .*PASS=1' "$work/log"
