#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="${1:-$repo/build_x86_64/hypershader.so}"
data="${2:-$repo/data}"
work="$(mktemp -d /tmp/hyper-exact-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-exact-composition.cpp" -o "$work/probe" $(pkg-config --libs libobs)
export MESA_SHADER_CACHE_DISABLE=true
for kind in ordinary custom animated graph; do
  mkdir -p "$work/$kind"
  unset HYPER_EXACT_CUSTOM HYPER_EXACT_DYNAMIC
  shader="$data/shaders/root/optical_halation.effect"
  case "$kind" in
    custom) export HYPER_EXACT_CUSTOM=1;;
    animated) export HYPER_EXACT_DYNAMIC=1; shader="$data/shaders/tests/exact_composition_animated.effect";;
    graph) export HYPER_EXACT_DYNAMIC=1; shader="$data/shaders/tests/two_buffer_graph.effect";;
  esac
  runner=(xvfb-run -a)
  if [[ "${HYPER_EXACT_DIRECT:-0}" == 1 ]]; then runner=(); fi
  (cd "$work/$kind" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" "${runner[@]}" timeout 45 "$work/probe" "$module" "$data" "$shader") >"$work/$kind.log" 2>&1 || {
    echo "FAIL $kind"; tail -55 "$work/$kind.log"; exit 1;
  }
  echo "PASS $kind"
  grep -E 'Loading up OpenGL on adapter|^EXACT_HS' "$work/$kind.log"
done
