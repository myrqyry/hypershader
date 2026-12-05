#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 5 ]]; then echo "Usage: $0 SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA U2NET_MODEL" >&2; exit 2; fi
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-living-sight-native.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-living-sight-native.cpp" -o "$work/probe" $(pkg-config --libs libobs)
export LD_LIBRARY_PATH="$(dirname "$1"):$(dirname "$3"):${LD_LIBRARY_PATH:-}"
HOME="$work/home" XDG_CONFIG_HOME="$work/home" timeout 60 "$work/probe" "$@" "$repo/data/shaders/root/filter.living_field.effect"
