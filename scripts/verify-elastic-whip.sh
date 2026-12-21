#!/usr/bin/env bash
# Compare the production Bézier SDF on the OBS OpenGL backend with a CPU oracle.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-elastic-whip.XXXXXX)"
trap 'rm -rf "$work"' EXIT
python3 - "$data/shaders/root/source.av4_elastic_whip.effect" "$work/distance.effect" <<'PY'
import sys
from pathlib import Path

source = Path(sys.argv[1]).read_text()
start = source.index("float sdBezier(")
end = source.index("float3 evalWhipScene(", start)
fixture = """
void hs_shade_pixel(out float4 fragColor, in float2 fragCoord) {
    float x = fragCoord.x;
    float2 p = x < 40.0 ? float2(0.08, 0.10) :
        (x < 80.0 ? float2(-0.08, 0.10) :
        (x < 120.0 ? float2(0.65, 0.52) : float2(0.12, 0.13)));
    float2 b = x < 120.0 ? float2(0.0, 1.0) : float2(0.0, 0.0);
    float d = sdBezier(p, float2(-0.4, 0.0), b, float2(0.4, 0.0));
    // Pack to two 8-bit channels with a sentinel for invalid results.
    float valid = (d >= 0.0 && d <= 1.0) ? 1.0 : 0.0;
    float distanceCode = floor(saturate(d) * 65535.0 + 0.5);
    float hi = floor(distanceCode / 256.0);
    fragColor = float4(hi / 255.0, (distanceCode - hi * 256.0) / 255.0, valid, 1.0);
}
HYPERSHADER_PIXEL_WRAPPER
"""
Path(sys.argv[2]).write_text(
    '#include "../../stdlib/hypershader_standard.glsl"\n'
    + source[start:end] + fixture
)
PY
LIBGL_ALWAYS_SOFTWARE=1 bash "$repo/scripts/probe-webgl2-pixels.sh" \
    "$work/distance.effect" "$module" "$data" --elastic-whip
