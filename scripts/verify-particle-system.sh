#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-particles.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-particle-system.cpp" -o "$work/test" $(pkg-config --libs libobs)
mkdir "$work/home"
(cd "$work" && HOME="$work/home" XDG_CONFIG_HOME="$work/home" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/test" "$module" "$data") >"$work/log" 2>&1 || { tail -70 "$work/log";exit 1; }
grep '^PARTICLE_' "$work/log"
