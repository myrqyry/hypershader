#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module required}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-bc1-probe.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-bc1-channel.cpp" -o "$work/probe" $(pkg-config --libs libobs)
python3 - "$work/valid.bc1.dds" "$work/bad.bc1.dds" "$work/valid.bc3.dds" "$work/mismatch.bc3.dds" <<'PYDDS'
import struct,sys
from pathlib import Path
header=[124,0x81007,4,8,16,0,1]+[0]*11+[32,4,0x31545844,0,0,0,0,0]+[0x1000,0,0,0,0]
data=b"DDS "+struct.pack("<31I",*header)+struct.pack("<HHIHHI",0xf800,0,0,0x07e0,0,0)
Path(sys.argv[1]).write_bytes(data)
Path(sys.argv[2]).write_bytes(data[:-1])
header[4]=32
header[20]=0x35545844
alpha=lambda a: bytes([a,0])+bytes(6)
bc3=b"DDS "+struct.pack("<31I",*header)+alpha(64)+struct.pack("<HHI",0xf800,0,0)+alpha(192)+struct.pack("<HHI",0x07e0,0,0)
Path(sys.argv[3]).write_bytes(bc3)
Path(sys.argv[4]).write_bytes(data)
PYDDS
# Optional independent end-to-end authoring check: use the real local
# exporter, while preserving the hand-authored blocks as the default oracle.
if [[ "${HS_ENCODE_FIXTURES:-0}" == 1 ]]; then
    python3 - "$work" <<'PYPNG'
from PIL import Image
from pathlib import Path
import sys
root=Path(sys.argv[1])
for mode,alpha in (("bc1",False),("bc3",True)):
    im=Image.new("RGBA",(8,4))
    im.paste((255,0,0,64 if alpha else 255),(0,0,4,4))
    im.paste((0,255,0,192 if alpha else 255),(4,0,8,4))
    im.save(root/(mode+".png"))
PYPNG
    for mode in bc1 bc3; do
        PYTHONDONTWRITEBYTECODE=1 python3 "$repo/tools/block_texture.py" "$work/$mode.png" "$work/encoded.$mode.dds" --format "${mode^^}"
        mv "$work/encoded.$mode.dds" "$work/valid.$mode.dds"
    done
fi
mkdir "$work/home"
status=0
if [[ "${HS_GPU_TEST:-0}" == 1 ]]; then
    (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" timeout 45 "$work/probe" "$module" "$data" "$work/valid.bc1.dds" "$work/bad.bc1.dds" "$work/valid.bc3.dds" "$work/mismatch.bc3.dds") >"$work/log" 2>&1 || status=$?
else
    (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" MESA_SHADER_CACHE_DISABLE=true LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/probe" "$module" "$data" "$work/valid.bc1.dds" "$work/bad.bc1.dds" "$work/valid.bc3.dds" "$work/mismatch.bc3.dds") >"$work/log" 2>&1 || status=$?
fi
grep 'Loading up OpenGL on adapter' "$work/log" || true
grep -E '^(BC[13]_SOURCE|COMPRESSED_SOURCE_PEER)' "$work/log" || tail -40 "$work/log"
if [[ "$status" == 0 ]]; then
    reuse=$(grep -c 'Compressed residency reused;' "$work/log" || true)
    retired=$(grep 'Compressed residency retired;' "$work/log" | tail -1)
    echo "COMPRESSED_SOURCE_RESIDENCY reuse=$reuse final=$retired"
    [[ "$reuse" -ge 1 && "$retired" == *'payload=0' ]] || status=1
fi
if [[ -n "${HS_AUDIT_LOG:-}" ]]; then cp "$work/log" "$HS_AUDIT_LOG"; fi
exit "$status"
