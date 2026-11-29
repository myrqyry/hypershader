#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?pass staged hypershader.so}")"
data="$(realpath "${2:?pass staged data directory}")"
work="$(mktemp -d /tmp/hs-plane9.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
cp -a "$data" "$work/data"
for f in filter.rain_drops filter.fluid_warper filter.gear_silhouette source.chromatic_smoke source.spectrum_ocean filter.fluid_painting filter.fluid_beat source.magic_smoke_box filter.shatter_scene source.gears_3d source.gear_wall source.night_spirits source.particle_worm source.fog_lights source.particle_star source.particle_spray source.blue_particles source.particle_traveler source.firewalker source.mirror_tunnel source.music_tunnel source.toon_knot source.cube_waves source.electrosphere source.fractal_sponge source.relief_tunnel source.music_waves source.sphere_beat source.wave_machine source.information_flow source.spider_web source.defense_grid source.wormhole source.sound_wire source.spectrum_radar; do
  test -f "$repo/docs/plane9-candidates/$f.effect" || { echo "MISSING $f"; exit 1; }
  cp "$repo/docs/plane9-candidates/$f.effect" "$work/data/shaders/root/"
done
cp "$repo/docs/plane9-candidates/plane9_particles.glsl" "$repo/docs/plane9-candidates/plane9_fluid.glsl" "$work/data/stdlib/"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-plane9-candidates.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 420 "$work/probe" "$module" "$work/data") >"$work/log" 2>&1 || status=$?
grep -E '^(PLANE9|error:)' "$work/log" || tail -40 "$work/log"
if [[ -n "${HS_PLANE9_LOG:-}" ]]; then cp "$work/log" "$HS_PLANE9_LOG"; fi
exit "$status"
