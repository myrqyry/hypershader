# BX3D Codec

Six independently authored native single-pass OBS effects inspired by the
[BX3D Engine for NES](https://bxfoundry.com/bx3d/) (universal 8×8 gradient tile
codebooks, MMC5 per-tile 4-color palettes, 32-view quantized 3D orbits,
16-scale sprite occlusion and Cinepak/Sega CD vector-tile FMV lineage).
No external textures, 3D meshes, or third-party shader runtimes are required.

Select the effects by their display names in the hypershader source or filter
picker.

| Lane | Effect | File | Method | Standard work per pixel |
| --- | --- | --- | --- | --- |
| Source | Universal Gradient Codebook | `source.bx3d_gradient_codebook.effect` | Raymarched 3D River Fork island quantized to 32 camera views, 8×8 gradient-plane fitting with 8-direction codebook snapping, 4×4 Bayer dithering and MMC5 per-tile palettes | 3 raymarches (0 taps) |
| Source | Breathing Earth Torchlit Codec | `source.bx3d_breathing_earth.effect` | Raymarched organic cavern tunnel with flickering point-light torch, per-tile MMC5 obsidian/ochre/ember bank selection and NES-grid Bayer dithering | 2 raymarches (0 taps) |
| Source | Sixteen-Scale Sprite Occluder | `source.bx3d_sprite_occluder.effect` | Multi-layer analytical 2.5D ridges, orbiting SDF lantern-bearer snapping across 16 discrete pixel scales and exact analytical ridge-height Z-occlusion | Analytical (0 taps) |
| Filter | MMC5 Gradient Tile Codec | `filter.bx3d_mmc5_codec.effect` | 5-tap 8×8 block analysis extracting local dark/light MMC5 endpoints and 2D luminance gradient with 8-direction codebook quantization and Bayer dithering | 6 input samples |
| Filter | 32-View Quantized Parallax Relief | `filter.bx3d_parallax_relief.effect` | 16-terrace luminance heightfield relief marching across 12 bounded depth slices along a 32-angle quantized camera orbit with ridge occlusion shading | Up to 16 input samples |
| Filter | Cinepak Vector-Tile Codec | `filter.bx3d_cinepak_tiles.effect` | Local-variance adaptive 8×8 / 4×4 quadtree subdivision with 2-endpoint + 2-dither-mix vector-tile codebook reconstruction and optional FMV chroma crush | 11 input samples |

Filters sample associated input via `hs_feedback_straight`, produce straight
Draw output, preserve center alpha, and short-circuit to straight source color
at Mix zero. Sources wrap time modulo 600 seconds to prevent long-session
precision drift.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature recipe.
Subtle and Extreme are manual recipes (not separate dropdown entries).

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Universal Gradient Codebook | Tile Size, Discrete Views, Orbit Speed, Bayer Dither, Codebook Angle Snap, CRT Palette Warmth | 6, 64, .35, .55, .50, .20 | 8, 32, .72, .85, 1, .35 | 12, 16, 1.35, 1, 1, .65 |
| Breathing Earth Torchlit Codec | Tile Size, Tunnel Travel Speed, Torch Flicker, Bayer Dither, Tile Seam Hint, Torch Reach | 6, .90, .12, .65, .05, 1.25 | 8, 1.35, .22, .90, .12, 1.05 | 12, 2.10, .38, 1, .28, .85 |
| Sixteen-Scale Sprite Occluder | Tile Size, Discrete Sprite Scales, Orbit Speed, Ridge Relief, Bayer Dither, Hill Crest Rim | 6, 24, .45, .65, .55, .25 | 8, 16, .85, .85, .85, .45 | 12, 8, 1.45, 1.25, 1, .80 |
| MMC5 Gradient Tile Codec | Mix, Tile Size, Bayer Dither, Codebook Angle Snap, MMC5 Chroma Boost, Tile Seam Hint | .55, 6, .50, .40, 1.05, .04 | 1, 8, .85, .85, 1.15, .08 | 1, 14, 1, 1, 1.35, .22 |
| 32-View Quantized Parallax Relief | Mix, Discrete Views, Orbit Speed, Relief Extrusion, Elevation Terraces, Ridge Occlusion | .65, 32, .35, .016, 24, .55 | 1, 32, .65, .036, 16, .90 | 1, 16, 1.25, .062, 8, 1.35 |
| Cinepak Vector-Tile Codec | Mix, Macro Tile Size, Quadtree Split Threshold, Bayer Dither, FMV Chroma Crush, Quadtree Seam Hint | .60, 8, .22, .55, .15, .04 | 1, 12, .14, .85, .35, .12 | 1, 20, .08, 1, .75, .30 |

## Native qualification

Run the focused native suite against a built module and data directory:

```sh
bash scripts/verify-shipped-shaders.sh build-rs/hypershader.so data --bx3d
```

For an available physical GPU X display, set `HS_TEST_HARDWARE_GL=1` and check
the adapter line.

The focused suite checks all six entries for native compilation, visible
control registration, actual pixel readback, visible animation on the three
generators, correct source/filter classification, no unrequested
audio/Sight/texture inputs, exact filter bypass at Mix zero, and translucent
alpha preservation. This is not a 4K frame-rate benchmark, cross-platform
qualification, or a live broadcast test.
