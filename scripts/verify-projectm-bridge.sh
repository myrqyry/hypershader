#!/usr/bin/env bash
# Developer-only qualification. Does not install into or modify OBS.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${PROJECTM_PREFIX:?Set PROJECTM_PREFIX to the pinned projectM 4.1.8 test install}"
export PKG_CONFIG_PATH="$PROJECTM_PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
test "$(pkg-config --modversion projectM-4)" = "4.1.8"
work="$(mktemp -d /tmp/hs-projectm-bridge-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread -I"$inc" \
  $(pkg-config --cflags projectM-4 egl gl) "$repo/scripts/verify-projectm-bridge.cpp" \
  -o "$work/proof" $(pkg-config --libs projectM-4 libobs egl gl) \
  -Wl,-rpath,"$PROJECTM_PREFIX/lib"
if ! timeout 60 "$work/proof" "${1:-640}" "${2:-360}" > "$work/proof.log" 2>&1; then
  tail -80 "$work/proof.log"
  exit 1
fi
if grep -E 'BRIDGE_FAIL|error: Failed to make context current' "$work/proof.log"; then exit 1; fi
grep -E '^PROJECTM|^OBS_EXACT' "$work/proof.log"
