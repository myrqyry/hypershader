#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?staged module}")"
data="$(realpath "${2:?staged data}")"
work="$(mktemp -d /tmp/hs-plane9-transition.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
cp -a "$data" "$work/data"
for n in burn shatter cube_switch swirl_grid water shockwave crumble cylinder banded_swirl pixelate bars blinds block circle_reveal circle_stretch clock_swipe close_horizontal column crossfade cube dissolve dropfade erode explode line_reveal lines pour radial_blur random_circle ripple rotate shrink slide_in smooth_swirl_grid swirl thrown_shard turn tv_off wave; do
 f="transition.plane9_$n.effect"
 test -f "$repo/docs/plane9-candidates/$f" || { echo "MISSING $f"; exit 1; }
 cp "$repo/docs/plane9-candidates/$f" "$work/data/shaders/root/"
done
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-plane9-transitions.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 240 "$work/probe" "$module" "$work/data") >"$work/log" 2>&1 || status=$?
grep -E '^PLANE9_TRANSITION' "$work/log" || tail -40 "$work/log"
if [[ -n "${HS_PLANE9_LOG:-}" ]]; then cp "$work/log" "$HS_PLANE9_LOG"; fi
exit "$status"
