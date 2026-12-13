#!/usr/bin/env bash
# Native preset picker regression. Optional Sight/Emulens modules and a local
# face model exercise the camera-like filter chain without a live camera.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
shift 2
work="$(mktemp -d "${TMPDIR:-/tmp}/hs-voronoi-switch.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
if [[ -n "${HS_SWITCH_FACE_MODEL:-}" ]]; then
 mkdir -p "$work/home/obs-studio/plugin_config/live-latent-lab-sight/models"
 cp -- "$HS_SWITCH_FACE_MODEL" "$work/home/obs-studio/plugin_config/live-latent-lab-sight/models/face_landmarker.task"
fi
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-voronoi-switch.cpp" -o "$work/probe" $(pkg-config --libs libobs)
if [[ "${HS_ASSEMBLY_HARDWARE:-0}" == 1 ]]; then
 env HOME="$work/home" XDG_CONFIG_HOME="$work/home" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" timeout 120 "$work/probe" "$module" "$data" "$@" >"$work/log" 2>&1 || { tail -50 "$work/log"; exit 1; }
else
 env HOME="$work/home" XDG_CONFIG_HOME="$work/home" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 120 "$work/probe" "$module" "$data" "$@" >"$work/log" 2>&1 || { tail -50 "$work/log"; exit 1; }
fi
grep '^SWITCH_PASS' "$work/log"
test "$(grep -c '^SWITCH_PASS' "$work/log")" -eq 6
if [[ -n "${HS_SWITCH_FACE_MODEL:-}" ]]; then
 grep 'Loaded face video tracker' "$work/log"
fi
