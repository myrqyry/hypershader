#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d "${HS_TEST_TMPDIR:-/tmp}/hs-stream-restore.XXXXXX")"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-stream-restoration.cpp" -o "$work/probe" $(pkg-config --libs libobs)
(cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}" xvfb-run -a timeout 25 "$work/probe" "$repo/data/shaders/root/stream-restoration/filter.stream_restoration.effect" "$@") >"$work/log" 2>&1 || { cat "$work/log"; exit 1; }
grep '^STREAM_RESTORE' "$work/log"
