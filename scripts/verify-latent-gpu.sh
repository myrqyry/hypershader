#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-latent-gpu.cpp" -o "$work/probe" $(pkg-config --libs libobs)
runner=(xvfb-run -a)
if [[ "${HS_LATENT_CURRENT_DISPLAY:-0}" == 1 ]]; then : "${DISPLAY:?Current display required}"; runner=(); fi
family="${1:-latent}"
case "$family" in latent|cel|numo|diffusion) ;; *) exit 2;; esac
if [[ "$family" == cel ]]; then python3 "$repo/scripts/test-cel-tensor-projection.py"; fi
python3 "$repo/scripts/test-tensor-axis.py"
shopt -s nullglob
files=("$repo"/data/shaders/root/*."$family"_*.effect)
if [[ "$family" == diffusion ]]; then
 files=("$repo"/data/shaders/root/source.diffusion_ribbons.effect "$repo"/data/shaders/root/source.diffusion_pigment.effect)
 for f in "${files[@]}"; do [[ -f "$f" ]]; done
else
 [[ "${#files[@]}" == 6 ]]
fi
for f in "${files[@]}"; do
 (cd "$work" && HOME="$work" XDG_CONFIG_HOME="$work" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 30 "$work/probe" "$f") >"$work/log" 2>&1 || { cat "$work/log"; exit 1; }
 grep -E 'Loading up OpenGL on adapter|^CEL_RESIDUAL|^LATENT_GPU' "$work/log"
done
