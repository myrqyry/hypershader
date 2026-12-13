#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?Qt-enabled module}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d "${HS_TYPE_TMPDIR:-/tmp}/hs-type-studio.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/home"
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-type-studio.cpp" -o "$work/probe" $(pkg-config --cflags --libs Qt6Widgets) $(pkg-config --libs libobs)
runner=(xvfb-run -a)
if [[ "${HS_TYPE_CURRENT_DISPLAY:-0}" == 1 ]]; then
  : "${DISPLAY:?Current X11 display required}"
  runner=()
fi
# The standard regression exercises the complete text + material path.
export HS_TYPE_TEST_VIDEO=1 HS_TYPE_TEST_LIVING=1
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 60 "$work/probe" "$module" "$data") >"$work/log" 2>&1 || status=$?
grep '^TYPE_STUDIO' "$work/log" || tail -30 "$work/log"
if [[ -n "${HS_TYPE_LOG:-}" ]]; then cp "$work/log" "$HS_TYPE_LOG"; fi
exit "$status"
