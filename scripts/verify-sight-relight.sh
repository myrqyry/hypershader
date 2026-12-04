#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-relight-XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -O2 -I"$inc" "$repo/scripts/verify-sight-relight-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
if [[ $# -gt 1 ]]; then
    echo "Usage: $0 [paired-frame-output-directory]" >&2
    exit 2
fi
if [[ $# -eq 1 ]]; then
    mkdir -p "$1"
    if [[ -n "$(find "$1" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
        echo "Paired-frame output directory must be empty" >&2
        exit 2
    fi
    mkdir "$1/bounce" "$1/reflection"
fi
xvfb-run -a timeout 25 "$work/probe" "$repo/data/shaders/root/filter.sight_relight.effect" "$@"
