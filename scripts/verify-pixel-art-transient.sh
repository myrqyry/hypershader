#!/usr/bin/env bash
# Compare the shipped current-frame graph with its persistent reference.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-pixel-parity.XXXXXX)"
trap 'rm -rf "$work"' EXIT
for mode in persistent transient; do
    mkdir -p "$work/$mode/home"
    cp -a "$repo/data" "$work/$mode/data"
done
shader=shaders/root/filter.pixel_art.effect
# Reference has identical shader arithmetic, just two history surfaces per pass.
sed -i -E '/^uniform int hs_pass_.*_transient = 1;/s/uniform int (hs_pass_.*)_transient = 1;/uniform texture2d \1_previous;/; /^uniform int hs_pass_.*_last_use =/d' "$work/persistent/data/$shader"
for size in even odd; do
    for mode in persistent transient; do
        copies=1
        [[ "$mode" == persistent ]] && copies=2
        extra=()
        [[ "$size" == odd ]] && extra+=(HS_PIXEL_ODD_SIZE=1)
        env "${extra[@]}" HS_PIXEL_EXPECT_COPIES="$copies" HS_PIXEL_DUMP="$work/$mode-$size.rgba" HS_PIXEL_LIVE_RESIZE=1 HS_PIXEL_RESIZE_DUMP="$work/$mode-$size-resize.rgba" \
          XDG_CONFIG_HOME="$work/$mode/home" \
          bash "$repo/scripts/verify-pixel-art-filter.sh" "$module" "$work/$mode/data" "$work/$mode/data/$shader" > "$work/$mode-$size.log" 2>&1 || { tail -50 "$work/$mode-$size.log"; exit 1; }
        grep -E 'Loading up OpenGL on adapter|^PIXEL_FILTER|^PIXEL_RESERVATION|^PIXEL_LIVE_RESIZE' "$work/$mode-$size.log"
    done
    cmp "$work/persistent-$size.rgba" "$work/transient-$size.rgba"
    cmp "$work/persistent-$size-resize.rgba" "$work/transient-$size-resize.rgba"
    echo "PIXEL_LIVE_RESIZE_RGBA_PARITY size=$size PASS=1"
    echo "PIXEL_TRANSIENT_RGBA_PARITY size=$size PASS=1"
done
