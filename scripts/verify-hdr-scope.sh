#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-hdr-scope-XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-hdr-scope.cpp" -o "$work/test" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
mkdir -p "$HOME" "$XDG_CONFIG_HOME"
if [[ "${HS_SCOPE_HARDWARE:-0}" == 1 ]]; then
 timeout 45 "$work/test" "$module" "$data" "$data/shaders/root/filter.hdr_scope.effect"
else
 xvfb-run -a timeout 45 "$work/test" "$module" "$data" "$data/shaders/root/filter.hdr_scope.effect"
fi
