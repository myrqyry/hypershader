#!/usr/bin/env bash
# Compare the same generated shader arithmetic with persistent/current-frame targets.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-voronoi-parity.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/reference"
cp -a "$repo/data/." "$work/reference/"
shader="$work/reference/shaders/root/filter.voronoi_assembly.effect"
sed -i -E '/^uniform int hs_pass_.*_transient = 1;/s/uniform int (hs_pass_.*)_transient = 1;/uniform texture2d \1_previous;/; /^uniform int hs_pass_.*_last_use =/d' "$shader"
HS_ASSEMBLY_PERSISTENT_REFERENCE=1 HS_ASSEMBLY_DUMP="$work/reference.rgba" bash "$repo/scripts/verify-voronoi-assembly.sh" "$module" "$work/reference"
HS_ASSEMBLY_DUMP="$work/transient.rgba" bash "$repo/scripts/verify-voronoi-assembly.sh" "$module" "$repo/data"
cmp "$work/reference.rgba" "$work/transient.rgba"
echo "ASSEMBLY_TRANSIENT_RGBA_PARITY bytes=$(wc -c < "$work/transient.rgba") PASS=1"
