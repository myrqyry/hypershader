#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d "${HS_ANIME_TMPDIR:-/tmp}/hs-anime-x2.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-anime4k-upscale.cpp" -o "$work/probe" $(pkg-config --libs libobs)
runner=(xvfb-run -a)
if [[ "${HS_ANIME_CURRENT_DISPLAY:-0}" == 1 ]]; then : "${DISPLAY:?X11 display required}";runner=();fi
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 60 "$work/probe" "$module" "$data") >"$work/log" 2>&1 || status=$?
grep '^ANIME4K_X2' "$work/log" || tail -25 "$work/log"
if [[ -n "${HS_ANIME_LOG:-}" ]]; then cp "$work/log" "$HS_ANIME_LOG";fi
exit "$status"
