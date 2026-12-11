#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-feedback-alpha.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-feedback-alpha.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
# Afterimage Press has a separately tracked history-lane double-composition
# failure. Reproduce explicitly with HS_FEEDBACK_ALPHA_MODES=filter.afterimage_press.
for name in ${HS_FEEDBACK_ALPHA_MODES:-filter.ink_currents filter.liquid_light filter.ripple_glass filter.vidicon_afterglow ink_reaction_buffers optical_halation}; do
 mkdir "$work/$name"
 (cd "$work/$name" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true xvfb-run -a timeout 25 "$work/probe" "$module" "$data" "$name") >"$work/$name.log" 2>&1 || status=1
 grep '^FEEDBACK_ALPHA' "$work/$name.log" || tail -25 "$work/$name.log"
done
exit "$status"
