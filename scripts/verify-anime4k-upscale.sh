#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d "${HS_ANIME_TMPDIR:-/tmp}/hs-anime-x2.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/home"
runner=(xvfb-run -a)
if [[ "${HS_ANIME_CURRENT_DISPLAY:-0}" == 1 ]]; then : "${DISPLAY:?X11 display required}";runner=();fi
for orientation in landscape portrait; do
    defines=()
    if [[ "$orientation" == portrait ]]; then defines=(-DHS_TEST_WIDTH=96 -DHS_TEST_HEIGHT=160);fi
    g++ -std=c++17 -O2 "${defines[@]}" -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" \
        "$repo/scripts/verify-anime4k-upscale.cpp" -o "$work/probe-$orientation" $(pkg-config --libs libobs)
    status=0
    (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true \
        "${runner[@]}" timeout 60 "$work/probe-$orientation" "$module" "$data") >"$work/log-$orientation" 2>&1 || status=$?
    printf 'ANIME4K_X2 orientation=%s\n' "$orientation"
    grep '^ANIME4K_X2' "$work/log-$orientation" || tail -25 "$work/log-$orientation"
    if (( status != 0 )); then
        if [[ -n "${HS_ANIME_LOG:-}" ]]; then cat "$work"/log-* > "$HS_ANIME_LOG";fi
        exit "$status"
    fi
done
if [[ -n "${HS_ANIME_LOG:-}" ]]; then cat "$work"/log-* > "$HS_ANIME_LOG";fi
