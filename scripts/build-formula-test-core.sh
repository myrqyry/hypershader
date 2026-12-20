#!/usr/bin/env bash
# Link the same pinned compiler and cache as the module into standalone probes.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
out="$(realpath "$1")"
gcc -std=c17 -O2 -fPIC -c "$repo/vendor/formula-core/tinyexpr/tinyexpr.c" -o "$out/tinyexpr.o"
g++ -std=c++20 -pedantic-errors -O2 -fPIC -I"$repo/vendor/formula-core" -I"$repo/vendor/formula-core/tinyexpr" -c "$repo/vendor/formula-core/formula-curve.cpp" -o "$out/formula.o"
g++ -std=c++20 -O2 -fPIC -I"$repo/vendor/formula-core" -c "$repo/src/interop/formula_cache.cpp" -o "$out/cache.o"
ar rcs "$out/libformula-test.a" "$out/formula.o" "$out/cache.o" "$out/tinyexpr.o"
