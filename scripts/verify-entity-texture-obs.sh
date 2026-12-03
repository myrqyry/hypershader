#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-entity-texture-XXXXXX)"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" \
 "$repo/scripts/verify-entity-texture-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
(cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" LIBGL_ALWAYS_SOFTWARE=1 \
 xvfb-run -a timeout 25 "$work/probe") >"$work/log" 2>&1 || { tail -60 "$work/log"; exit 1; }
grep '^ENTITY_TEXTURE_GPU' "$work/log"
grep -q 'PASS=1' "$work/log"
