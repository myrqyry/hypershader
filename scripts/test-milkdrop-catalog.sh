#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -pthread -DHS_HAVE_PROJECTM -DHAVE_LIBCURL \
    -I"$(pkg-config --variable=includedir libobs)/obs" $(pkg-config --cflags libcurl) \
    "$repo/scripts/test-milkdrop-catalog.cpp" $(pkg-config --libs libobs libcurl) -o "$work/catalog"
"$work/catalog"
