#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-milkdrop-source-XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
export XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}"
mkdir "$work/home"
# CI uses only the original local cache fixture. A dead proxy makes an
# accidental external HTTPS fetch fail instead of hiding a dependency.
if [[ -z "${HS_MILKDROP_CATALOG_LIVE:-}" ]]; then
  export https_proxy=http://127.0.0.1:9 HTTPS_PROXY=http://127.0.0.1:9
  export all_proxy=http://127.0.0.1:9 ALL_PROXY=http://127.0.0.1:9 no_proxy= NO_PROXY=
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++20 -O2 -pthread -I"$inc" "$repo/scripts/verify-milkdrop-source.cpp" -o "$work/probe" $(pkg-config --libs libobs)
module="${HYPERSHADER_MODULE:?Provide the built hypershader module}"
data="${HYPERSHADER_DATA:-$repo/data}"
if ! (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" timeout "${HS_MILKDROP_TEST_TIMEOUT:-120}" "$work/probe" "$module" "$data" "$work") > "$work/probe.log" 2>&1; then
  tail -120 "$work/probe.log";exit 1
fi
grep -E '^MILKDROP_' "$work/probe.log"
