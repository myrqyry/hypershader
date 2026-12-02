#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -pthread -I"$repo/src" "$repo/scripts/verify-noise-field-cache.cpp" -o "$work/probe"
"$work/probe"
