#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-particle-recipe.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -fPIC -O2 "$repo/scripts/verify-particle-recipe.cpp" -o "$work/probe" $(pkg-config --cflags --libs Qt6Core)
"$work/probe" "$repo/data/shaders/root/filter.particle_fountain.effect"
