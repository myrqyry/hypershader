#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-face-paint.XXXXXX)"
trap 'rm -rf "$work"' EXIT
python3 - "$repo" "$work" <<'PYCODE'
from pathlib import Path
import sys
repo,work=map(Path,sys.argv[1:])
effect=(repo/"data/shaders/root/face-art/filter.face_paint.effect").read_text()
(work/"paint.effect").write_text(effect.replace('#include "face_atlas.glsl"',(repo/"data/stdlib/face_atlas.glsl").read_text()))
PYCODE
inc="$(pkg-config --variable=includedir libobs)/obs"
cc -std=c11 -O2 -I"$repo/src" -I"$inc" -c "$repo/src/mediapipe/face_surface.c" -o "$work/surface.o"
c++ -std=c++17 -O2 -I"$repo/src" -I"$inc" "$repo/scripts/verify-face-paint-obs.cpp" "$work/surface.o" -o "$work/probe" $(pkg-config --libs libobs) -lm
(cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true xvfb-run -a timeout 25 "$work/probe" "$repo/data/effects/face_surface.effect" "$work/paint.effect") >"$work/log" 2>&1 || { tail -60 "$work/log"; exit 1; }
grep 'FACE_PAINT .*PASS=1' "$work/log"
