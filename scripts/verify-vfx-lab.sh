#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
data="$(realpath "${2:?data}")"
for n in portal hyperspace ember_dissolve ember_particles scan_reveal fracture spatial_gallery organic_dissolve voronoi_assembly; do
  test -s "$data/shaders/root/vfx-lab/transition.vfx_$n.effect" || { echo "MISSING $n"; exit 1; }
done
HS_VFX_LAB=1 "$repo/scripts/verify-transitionfx.sh" "$1" "$data"
