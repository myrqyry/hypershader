#!/usr/bin/env bash
# Opt-in real local model integration. No downloads or live OBS changes.
set -euo pipefail
if [[ $# != 5 && $# != 6 ]]; then
 echo "Usage: $0 SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL [CUTOUT_MODEL]" >&2
 exit 2
fi
repo="$(cd "$(dirname "$0")/.." && pwd)"
args=()
for arg in "$@"; do args+=("$(realpath "$arg")"); done
work="$(mktemp -d /tmp/hs-tessera-live.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
c++ -std=c++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-tessera-live.cpp" -o "$work/probe" $(pkg-config --libs libobs)
runner=(env LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a)
if [[ "${HS_TESSERA_CURRENT_DISPLAY:-0}" == 1 ]]; then
    : "${DISPLAY:?Current X11 display required}"
    runner=(env -u LIBGL_ALWAYS_SOFTWARE)
fi
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 150 "$work/probe" "${args[@]}") >"$work/log" 2>&1 || status=$?
grep '^TESSERA_LIVE' "$work/log" || tail -40 "$work/log"
if [[ -n "${HS_TESSERA_LOG:-}" ]]; then cp "$work/log" "$HS_TESSERA_LOG"; fi
exit "$status"
