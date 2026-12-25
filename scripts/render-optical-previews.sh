#!/usr/bin/env bash
# Native optical catalog stills from the actual hypershader module.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:-$repo/build-rs/hypershader.so}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-optical-preview.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"
g++ -std=c++17 -O2 -DHS_TEST_WIDTH=320 -DHS_TEST_HEIGHT=192 \
  -I"$(pkg-config --variable=includedir libobs)/obs" -I"$repo/src" \
  "$repo/scripts/verify-shipped-shaders.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for shader in optical_halation.effect source.lookdev_splat_bokeh.effect filter.xmas_hearth_halation.effect; do
  if ! (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 \
      HS_OPTICAL_PREVIEW_DIR="$work" xvfb-run -a timeout 90 "$work/probe" "$module" "$data" "$shader") >"$work/log" 2>&1; then
    tail -50 "$work/log"; exit 1
  fi
  grep -E '^SHIPPED_(OPTICAL_PREVIEW|TOTAL)' "$work/log"
done
python3 - "$work" "$data" <<'PY'
from pathlib import Path
from hashlib import sha256
from PIL import Image
import sys

work, data = map(Path, sys.argv[1:])
root = data / "shaders/root"
for ppm in sorted(work.glob("*.ppm")):
    shader = root / (ppm.stem + ".effect")
    digest = sha256(shader.read_bytes()).hexdigest()[:16]
    target = shader.parent / "previews" / (shader.stem + "-" + digest + ".png")
    target.parent.mkdir(exist_ok=True)
    image = Image.open(ppm)
    assert image.size == (320, 192) and image.mode == "RGB"
    image.save(target)
    print(target)
PY
