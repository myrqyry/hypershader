#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-particles.XXXXXX)"
trap 'rm -rf "$work"' EXIT
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-particle-system.cpp" -o "$work/test" $(pkg-config --libs libobs)
mkdir "$work/home"
python3 - "$work/transparent.png" "$work/red.png" <<'PYIMG'
from PIL import Image
import sys
Image.new("RGBA",(16,16),(255,255,255,0)).save(sys.argv[1])
Image.new("RGBA",(16,16),(255,0,0,255)).save(sys.argv[2])
PYIMG
run_probe() {
    cd "$work"
    export HOME="$work/home" XDG_CONFIG_HOME="$work/home"
    if [[ "${HS_PARTICLE_HARDWARE:-0}" == 1 ]]; then
        timeout 85 "$work/test" "$module" "$data" "$work/transparent.png" "$work/red.png"
    else
        LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 85 "$work/test" "$module" "$data" "$work/transparent.png" "$work/red.png"
    fi
}
(run_probe) >"$work/log" 2>&1 || { tail -70 "$work/log";exit 1; }
grep -E '^PARTICLE_|Loading up OpenGL on adapter' "$work/log"
