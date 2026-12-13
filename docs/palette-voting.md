# Pixel Art — Palette Voting

A native HyperShader filter independently inspired by the hard-pixel palette
resolve in [pixelart-gaussiansplat](https://github.com/cobanov/pixelart-gaussiansplat).
This is a 2D video effect, not a Gaussian splat renderer or a port of the
upstream renderer. The existing Detail Pixel Art effect is unchanged.

For each screen-aligned art cell, sample four quadrant centers within the
actual cell extent, including truncated right/bottom cells. Eligible samples
are independently mapped to a fixed 16-color SDR sRGB palette by OKLab
distance, with optional chroma-weighted hue rotation penalty
`hue_preserve * max(0, |a||b| - dot(a,b))` for the two chroma vectors.
The winning swatch has the most votes; ties choose the first eligible
sample in raster order. At full mix an accepted cell emits a palette
swatch rather than an averaged intermediate material color. Cells with
insufficient eligible samples retain the input. Per-pixel input alpha is
preserved, including partial transparency; associated input is converted
to straight RGB for the native Draw contract. This is not silhouette
reconstruction. Zero mix is exact dry; partial mix deliberately blends.

## Controls

| Control | Range | Default |
| --- | --- | --- |
| Pixel Size | 4–24 px | 8 |
| Minimum Covered Samples | 1–4 | 2 |
| Sample Alpha Threshold | 0.05–1 | 0.5 |
| Hue Preservation | 0–4 | 1 |
| Effect Mix | 0–1 | 1 |

The one-quarter-width/height transient RGBA8 atlas holds one result per
art cell (unused slots return immediately). Draw reads the corresponding
atlas texel using point sampling. At a 4px cell the active atlas occupies
roughly 1/16 of the original pixel count. Larger cells reduce the active
sample count but not the allocated atlas size. The palette is original;
its OKLab constants are precomputed. This assumes SDR sRGB input for
perceptual matching; HDR and alternate color spaces are unqualified.

Palette hex: 172033, 34405b, 65748c, aab9c5, f3e7ce, 7e333e, ce6257,
f3a365, f5d875, 3c5a40, 638b58, a9c778, 285b6d, 55a6ac, 5d4b82, a88ac2.

## Verification

`bash scripts/verify-palette-vote.sh` compiles and runs the real effect
through libobs OpenGL. `HS_PROBE_CURRENT_DISPLAY=1` selects the actual
local GPU when an authorized display is available. The 19x13 synthetic
fixture verifies a 3:1 vote, deterministic 2:2 tie, strict coverage
fallback, clipped edge cells, alpha, bypass, pixel size, hue penalty
and threshold response. Passed Mesa llvmpipe and RTX 2070 SUPER.
The shipped-shader audit additionally runs the actual HyperShader
filter with all five properties and a translucent premultiplied fixture,
including exact composed dry output. Passed Mesa. Native CI tests the
staged shader. Full-size throughput and other platforms remain unqualified.

Custom palettes, silhouette ink, optional dithering, and a transparent
browser-source splat diorama renderer are separate follow-on features.
