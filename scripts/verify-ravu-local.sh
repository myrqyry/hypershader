#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"; data="$(realpath "${2:?data}")"; args=()
if [[ -n "${3:-}" ]]; then args+=("$(realpath "$3")");fi
work="$(mktemp -d "${HS_TEST_TMPDIR:-/tmp}/hs-ravu.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/home"
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-ravu-local.cpp" -o "$work/probe" $(pkg-config --libs libobs)
runner=(xvfb-run -a env LIBGL_ALWAYS_SOFTWARE=1)
if [[ ${HS_TEST_HARDWARE_GL:-0} == 1 ]]; then : "${DISPLAY:?existing X display required}";runner=(env -u LIBGL_ALWAYS_SOFTWARE);fi
(cd "$work" && HOME="$work/home" XDG_CONFIG_HOME="$work/home" "${runner[@]}" timeout 45 "$work/probe" "$module" "$data" "${args[@]}") >"$work/log" 2>&1 || { tail -50 "$work/log"; exit 1; }
grep -E 'Loading up OpenGL on adapter|^RAVU_' "$work/log"

if [[ -n "${HS_RAVU_EVIDENCE:-}" && ${#args[@]} == 1 ]]; then
    mkdir "${HS_RAVU_EVIDENCE}"
    cp "$work/input.rgba" "$work/output.rgba" "${HS_RAVU_EVIDENCE}/"
fi
