#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d "${HS_FINISH_TMPDIR:-/tmp}/hs-reference-finish.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
python3 - "$work/small.png" <<'PYTEST'
# Deterministic fixture; avoid a Pillow dependency on native CI runners.
import struct, sys, zlib
def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
with open(sys.argv[1], "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n")
    f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", 16, 12, 8, 2, 0, 0, 0)))
    f.write(chunk(b"IDAT", zlib.compress((b"\0" + bytes([20, 30, 40]) * 16) * 12)))
    f.write(chunk(b"IEND", b""))
PYTEST
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-reference-finish.cpp" -o "$work/probe" $(pkg-config --libs libobs)
runner=(xvfb-run -a)
if [[ "${HS_FINISH_CURRENT_DISPLAY:-0}" == 1 ]]; then
    : "${DISPLAY:?Current X11 display required}"
    runner=()
fi
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 50 "$work/probe" "$module" "$data" "$work/small.png") >"$work/log" 2>&1 || status=$?
grep -E '^REFERENCE_(FINISH|EXTRA)' "$work/log" || tail -30 "$work/log"
if [[ -n "${HS_FINISH_LOG:-}" ]]; then cp "$work/log" "$HS_FINISH_LOG"; fi
exit "$status"
