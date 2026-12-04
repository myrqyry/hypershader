#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module required}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-bc1-probe.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-bc1-channel.cpp" -o "$work/probe" $(pkg-config --libs libobs)
python3 - "$work/valid.bc1.dds" "$work/bad.bc1.dds" <<'PYDDS'
import struct,sys
from pathlib import Path
header=[124,0x81007,4,8,16,0,1]+[0]*11+[32,4,0x31545844,0,0,0,0,0]+[0x1000,0,0,0,0]
data=b"DDS "+struct.pack("<31I",*header)+struct.pack("<HHIHHI",0xf800,0,0,0x07e0,0,0)
Path(sys.argv[1]).write_bytes(data)
Path(sys.argv[2]).write_bytes(data[:-1])
PYDDS
mkdir "$work/home"
status=0
if [[ "${HS_GPU_TEST:-0}" == 1 ]]; then
    (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" timeout 45 "$work/probe" "$module" "$data" "$work/valid.bc1.dds" "$work/bad.bc1.dds") >"$work/log" 2>&1 || status=$?
else
    (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/probe" "$module" "$data" "$work/valid.bc1.dds" "$work/bad.bc1.dds") >"$work/log" 2>&1 || status=$?
fi
grep 'Loading up OpenGL on adapter' "$work/log" || true
grep '^BC1_SOURCE' "$work/log" || tail -40 "$work/log"
if [[ -n "${HS_AUDIT_LOG:-}" ]]; then cp "$work/log" "$HS_AUDIT_LOG"; fi
exit "$status"
