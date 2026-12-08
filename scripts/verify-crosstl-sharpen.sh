#!/usr/bin/env bash
# Build the actual Szion shader using the shared experimental compiler, then
# compare the native filter to an independent CPU reference. No installed files
# are changed, and the generated effect remains in the temporary test directory.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
bridge="${CROSSTL_BRIDGE_ROOT:-$root/../.experiments/naga-crosstl-probe}"
source="${SZION_SHARPEN_SOURCE:-$root/../szion/src/editor/effects/sources/adaptiveSharpen.frag.glsl}"
module="${1:-$HOME/.config/obs-studio/plugins/hypershader/bin/64bit/hypershader.so}"
data="${2:-$HOME/.config/obs-studio/plugins/hypershader/data}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
test -f "$source"
test -x "$bridge/.venv/bin/python"
"$bridge/.venv/bin/python" "$bridge/obs_effect.py" "$source" "$work/adaptive-sharpen.effect"
sha256sum "$source" "$work/adaptive-sharpen.effect" "$module"
bash "$root/scripts/probe-webgl2-pixels.sh" "$work/adaptive-sharpen.effect" "$module" "$data" --adaptive-sharpen
