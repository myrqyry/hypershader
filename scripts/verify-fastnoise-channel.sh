#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module required}")"
data="$(realpath "${2:-$repo/data}")"
mode="${3:-enabled}"
work="$(mktemp -d /tmp/hs-fastnoise-probe.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-fastnoise-channel.cpp" -o "$work/probe" $(pkg-config --libs libobs)
mkdir "$work/home"
# Deterministic grayscale PNG, no third-party image package.
python3 - "$work/fixture.png" <<'PNG'
import sys,struct,zlib
from pathlib import Path
def chunk(name, payload):
    return struct.pack(">I",len(payload))+name+payload+struct.pack(">I",zlib.crc32(name+payload))
rows=b"".join(bytes([0])+bytes(x*2 for x in range(128)) for _ in range(128))
Path(sys.argv[1]).write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",128,128,8,0,0,0,0))+chunk(b"IDAT",zlib.compress(rows))+chunk(b"IEND",b""))
PNG
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/probe" "$module" "$data" "$mode" "$work/fixture.png") >"$work/log" 2>&1 || status=$?
grep '^FASTNOISE_' "$work/log" || tail -40 "$work/log"
if [[ "$mode" != disabled && "$status" == 0 ]]; then
    count=$(grep -Fc 'Generated procedural field mode=0 size=128 seed=17 octaves=3 scale=8 tile=1' "$work/log" || true)
    echo "FASTNOISE_CACHE shared_recipe_generations=$count expected=1"
    [[ "$count" == 1 ]] || status=1
fi
if [[ -n "${HS_AUDIT_LOG:-}" ]]; then cp "$work/log" "$HS_AUDIT_LOG"; fi
exit "$status"
