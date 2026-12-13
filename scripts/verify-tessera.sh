#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-tessera.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-tessera-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 60 "$work/probe" "$repo/data/shaders/root/tessera") >"$work/log" 2>&1 || status=$?
grep '^TESSERA ' "$work/log" || tail -40 "$work/log"
if [[ -n "${HS_TESSERA_LOG:-}" ]]; then cp "$work/log" "$HS_TESSERA_LOG"; fi
exit "$status"
