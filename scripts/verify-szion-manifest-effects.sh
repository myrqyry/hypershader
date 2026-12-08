#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
bridge="${CROSSTL_BRIDGE_ROOT:-$root/../.experiments/naga-crosstl-probe}"
szion="${SZION_ROOT:-$root/../szion}"
module="${1:-$HOME/.config/obs-studio/plugins/hypershader/bin/64bit/hypershader.so}"
data="${2:-$HOME/.config/obs-studio/plugins/hypershader/data}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
for pair in stylize.posterize:posterize color.adjust:color-adjust; do
    id="${pair%:*}"; name="${pair#*:}"
    (cd "$szion" && node tools/shaders/export-native-scalar.mjs "$id" "$work/$name.json")
    "$bridge/.venv/bin/python" "$bridge/manifest_effect.py" "$work/$name.json" "$work/$name.effect"
    sha256sum "$work/$name.json" "$work/$name.effect"
    bash "$root/scripts/probe-webgl2-pixels.sh" "$work/$name.effect" "$module" "$data" "--$name"
done
for id in stylize.pixelate signal.chromatic-split; do
    if (cd "$szion" && node tools/shaders/export-native-scalar.mjs "$id" "$work/rejected.json") >"$work/rejected.log" 2>&1; then
        echo "Unexpected supported effect: $id" >&2; exit 1
    fi
    test ! -e "$work/rejected.json"
    echo "REJECTED_UNSUPPORTED $id"
done
