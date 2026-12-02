#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
data="$(realpath "${2:-$repo/data}")"
test -s "$data/shaders/root/source.texture_channel_pack.effect" || { echo "MISSING live pack shader"; exit 1; }
work="$(mktemp -d /tmp/hs-channel-pack.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
python3 - "$work" <<'PY'
from PIL import Image
from pathlib import Path
import sys
root=Path(sys.argv[1])
Image.new("RGB",(16,12),(10,40,80)).save(root/"one.png")
Image.new("RGB",(7,11),(20,70,100)).save(root/"two.png")
PY
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" "$repo/scripts/verify-channel-pack.cpp" -o "$work/probe" $(pkg-config --libs libobs)
status=0
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true xvfb-run -a timeout 45 "$work/probe" "$module" "$data" "$work/one.png" "$work/two.png") >"$work/log" 2>&1 || status=$?
grep '^CHANNEL_PACK' "$work/log" || tail -50 "$work/log"
if [[ -n "${HS_PACK_LOG:-}" ]]; then cp "$work/log" "$HS_PACK_LOG"; fi
exit "$status"
