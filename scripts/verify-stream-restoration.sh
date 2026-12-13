#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d "${HS_TEST_TMPDIR:-/tmp}/hs-stream-restore.XXXXXX")"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$repo/src" "$repo/scripts/verify-restoration-pressure.cpp" -o "$work/pressure"
"$work/pressure"
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-stream-restoration.cpp" -o "$work/probe" $(pkg-config --libs libobs)
run_probe() {
    local seconds="$1" log="$2"
    shift 2
    if [[ ${HS_TEST_HARDWARE_GL:-0} == 1 ]]; then
        : "${DISPLAY:?Hardware qualification needs an existing X display}"
        (cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" MESA_SHADER_CACHE_DISABLE=true env -u LIBGL_ALWAYS_SOFTWARE timeout "$seconds" "$work/probe" "$@") >"$log" 2>&1
    else
        (cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout "$seconds" "$work/probe" "$@") >"$log" 2>&1
    fi
}
run_probe 25 "$work/log" "$data/shaders/root/stream-restoration/filter.stream_restoration.effect" "$@" || { cat "$work/log"; exit 1; }
grep -E '^(STREAM_RESTORE|info: Loading up OpenGL on adapter)' "$work/log"
run_probe 55 "$work/adaptive.log" --adaptive "$data/shaders/root/stream-restoration/filter.adaptive_restoration.effect" "$@" || { cat "$work/adaptive.log"; exit 1; }
grep -E '^(NLM_|SEEK_|PATCH_|ADAPTIVE_|PRESSURE_LOAD|STREAM_RESTORE|info: Loading up OpenGL on adapter)' "$work/adaptive.log"
