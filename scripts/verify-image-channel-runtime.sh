#!/usr/bin/env bash
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
work="$(mktemp -d /tmp/hyper-image-runtime-XXXXXX)"
trap 'rm -rf "$work"' EXIT

python3 - "$work/channel.png" <<'PY'
import struct
import sys
import zlib
from pathlib import Path

def chunk(name, payload):
    return struct.pack(">I", len(payload)) + name + payload + struct.pack(">I", zlib.crc32(name + payload))

rows = [
    bytes([0, 255, 0, 0, 255, 0, 255, 0, 255]),
    bytes([0, 0, 0, 255, 255, 255, 255, 255, 255]),
]
png = (
    b"\x89PNG\r\n\x1a\n"
    + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 6, 0, 0, 0))
    + chunk(b"IDAT", zlib.compress(b"".join(rows)))
    + chunk(b"IEND", b"")
)
Path(sys.argv[1]).write_bytes(png)
PY

printf %s R0lGODlhAgACAIEAAP8AAAAAAAAAAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQACgAAACwAAAAAAgACAAAIBgABCAQQEAAh+QQBCgABACwAAAAAAgACAIEAgAAAAAAAAAAAAAAIBgABCAQQEAAh+QQBCgABACwAAAAAAgACAIEAAP8AAAAAAAAAAAAIBgABCAQQEAA7 | base64 -d > "$work/animated.gif"

printf %s R0lGODlhAgACAIEAAP8AAAAAAAAAAAAAACH5BAAKAAAALAAAAAACAAIAAAgGAAEIBBAQACH5BAEKAAEALAAAAAACAAIAgQCAAAAAAAAAAAAAAAgGAAEIBBAQACH5BAEKAAEALAAAAAACAAIAgQAA/wAAAAAAAAAAAAgGAAEIBBAQADs= | base64 -d > "$work/oneshot.gif"

# Asymmetric, independently authored BC1 blocks: red left, green right.
python3 - "$work/channel.bc1.dds" "$work/bad.bc1.dds" "$work/channel.bc3.dds" "$work/mismatch.bc3.dds" "$work/alias.bc1.dds" "$work/changed.bc1.dds" <<'PYDDS'
import struct,sys
from pathlib import Path
header=[124,0x81007,4,8,16,0,1]+[0]*11+[32,4,0x31545844,0,0,0,0,0]+[0x1000,0,0,0,0]
data=b"DDS "+struct.pack("<31I",*header)+struct.pack("<HHIHHI",0xf800,0,0,0x07e0,0,0)
Path(sys.argv[1]).write_bytes(data)
Path(sys.argv[2]).write_bytes(data[:-1])
# BC3: fixed intermediate alpha endpoints (64 and 192); RGB remains red/green.
header[4]=32
header[20]=0x35545844
alpha=lambda a: bytes([a,0])+bytes(6)
bc3=b"DDS "+struct.pack("<31I",*header)+alpha(64)+struct.pack("<HHI",0xf800,0,0)+alpha(192)+struct.pack("<HHI",0x07e0,0,0)
Path(sys.argv[3]).write_bytes(bc3)
Path(sys.argv[4]).write_bytes(data)
Path(sys.argv[5]).write_bytes(data)
Path(sys.argv[6]).write_bytes(data[:128]+struct.pack("<HHIHHI",0x001f,0,0,0xffff,0,0))

PYDDS

obs32_include="$(pkg-config --variable=includedir libobs)/obs"
gcc -std=c17 -O1 -I"$repo/src" -I"$obs32_include" \
    -c "$repo/src/channel_image_compat.c" -o "$work/compat.o"
gcc -std=c17 -O1 -I"$repo/src" -I"$obs32_include" \
    -c "$repo/scripts/verify-image-channel-runtime.c" -o "$work/test.o"
g++ -std=c++17 -O1 -pthread -DHS_COMPRESSED_TEXTURE_BUDGET_BYTES=48 -I"$repo/src" -I"$obs32_include" \
    -c "$repo/src/channel_image_worker.cpp" -o "$work/worker.o"
g++ -pthread "$work/test.o" "$work/compat.o" "$work/worker.o" \
    $(pkg-config --libs libobs) -ldl -o "$work/image-runtime"

echo "OBS32 host runtime:"
(cd "$work" && xvfb-run -a "$work/image-runtime" "$work/channel.png" "$work/animated.gif" "$work/oneshot.gif" "$work/channel.bc1.dds" "$work/bad.bc1.dds" "$work/channel.bc3.dds" "$work/mismatch.bc3.dds" "$work/alias.bc1.dds" "$work/changed.bc1.dds")

flatpak_location="$(flatpak info --show-location com.obsproject.Studio)"
test -r "$flatpak_location/files/include/obs/obs-config.h"
grep -q '#define LIBOBS_API_MAJOR_VER 33' "$flatpak_location/files/include/obs/obs-config.h"

echo "OBS33 Flatpak runtime using the same OBS32-built binary:"
(cd "$work" && xvfb-run -a flatpak run \
    --filesystem="$work" \
    --command="$work/image-runtime" \
    com.obsproject.Studio "$work/channel.png" "$work/animated.gif" "$work/oneshot.gif" "$work/channel.bc1.dds" "$work/bad.bc1.dds" "$work/channel.bc3.dds" "$work/mismatch.bc3.dds" "$work/alias.bc1.dds" "$work/changed.bc1.dds")
