# BX Video 1

Six independently authored native single-pass OBS effects inspired by
[BX Foundry — NES Full Motion Video Converter (`BX Video 1`)](https://bxfoundry.com/nes_video/)
(shared 256 KiB CHR-ROM universal gradient tile libraries, 1.25 MiB MMC5 ROM
bank strata, *Breathing Earth* isometric 2bpp topography, MMC5 `8×8` vs. MMC3
`16×16` attribute clash, and 1-bit DPCM scanline delta-modulation). No external
textures, lookup tables, or third-party shader runtimes are required.

Select the effects by their display names in the hypershader source or filter
picker.

| Lane | Effect | File | Method | Standard work per pixel |
| --- | --- | --- | --- | --- |
| Source | Universal Gradient Atlas | `source.bxvid_gradient_atlas.effect` | 256×224-style PPU nametable fitting 2D potential-field gradients per 8×8 tile, quantized to discrete angle/slope bins with 4×4 Bayer dithering and 30/15 fps cadence | Analytical (0 taps) |
| Source | Cartridge Bank Strata | `source.bxvid_cartridge_strata.effect` | Proportional 1.25 MiB MMC5 ROM bank cross-section (`Graphics`, `Frame Records`, `Sound`, `Vectors`, `Unused`) with bank-specific signal waves and seam phosphor glow | Analytical (0 taps) |
| Source | Breathing Earth Topograph | `source.bxvid_earth_topograph.effect` | Orthographic sphere-traced ridged fBm topography (max 44 steps) with elevation contours, world-space projected 4×4 Bayer dithering and 4 NES elevation subpalettes | Raymarch (0 taps) |
| Filter | BX Video 1 Gradient Codec | `filter.bxvid_gradient_codec.effect` | 4-quadrant 8×8 planar luminance regression snapped to a universal gradient dictionary with 2bpp Bayer dithering and switchable MMC5 (`8×8`) / MMC3 (`16×16`) chroma attributes | 5–6 input samples |
| Filter | MMC5 ExGrafix Attribute Lensing | `filter.bxvid_exgrafix_lensing.effect` | 4-tap cross-Sobel edge energy decoupling crisp luminance from localized 16×16 chroma attribute snapping, edge-reactive 8×8 dithering and tile rim highlights | 6 input samples |
| Filter | DPCM Delta-Modulated Stream | `filter.bxvid_dpcm_stream.effect` | 8-tap horizontal scanline 1-bit NES DPCM slope-overload accumulator producing stepped contour telemetry, flat-field granular tick and preserved chroma carry | 9 input samples |

Filters sample associated input via `hs_feedback_straight`, produce straight
Draw output, preserve center alpha, and short-circuit to straight source color
at Mix zero. Sources wrap time modulo 600 seconds to prevent long-session
precision drift.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature recipe.
Subtle and Extreme are manual recipes (not separate dropdown entries).

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Universal Gradient Atlas | Vertical Tile Rows, Mapper Cadence, Dictionary Angles, Dictionary Slopes, Bayer Dither, Palette | 36, 30, 24, 8, .65, 2 | 28, 30, 16, 6, .85, 0 | 18, 15, 8, 3, 1.15, 1 |
| Cartridge Bank Strata | Bank-Switch Clock, Strata Warp Depth, Address Bus Density, Seam Phosphor Glow, Micro-Dither | 30, .015, 16, .45, .20 | 30, .035, 24, .75, .35 | 15, .075, 48, 1.35, .75 |
| Breathing Earth Topograph | Terrain Frequency, Ridge Relief, Flyover Speed, World Bayer Dither, Palette, Strata Contours | 1.0, .65, .32, .65, 2, .35 | 1.35, .92, .55, .90, 0, .55 | 2.1, 1.35, 1.15, 1.15, 1, .90 |
| BX Video 1 Gradient Codec | Mix, Vertical Tile Rows, Mapper, Palette, Dictionary Angles, Bayer Dither | .55, 40, 0, 0, 24, .65 | 1, 28, 0, 0, 16, .90 | 1, 22, 1, 2, 8, 1.15 |
| MMC5 ExGrafix Attribute Lensing | Mix, Vertical Tile Rows, Attribute Clash Threshold, 16×16 Chroma Snap, Tile Rim Highlight | .65, 36, .18, .65, .20 | 1, 28, .14, .85, .35 | 1, 18, .06, 1.0, .65 |
| DPCM Delta-Modulated Stream | Mix, Delta Step Size, Scanline Stride, Slope Overload Rim, Chroma Carry | .60, .06, 1.5, .55, .85 | 1, .11, 2.5, 1.05, .68 | 1, .22, 5.0, 1.75, .20 |

## Native qualification

Run the focused native suite against a built module and data directory:

```sh
bash scripts/verify-shipped-shaders.sh build-rs/hypershader.so data --bxvid
```

For an available physical GPU X display, set `HS_TEST_HARDWARE_GL=1` and check
the adapter line.

The focused suite checks all six entries for native compilation, visible
control registration, actual pixel readback, visible animation on the three
generators, correct source/filter classification, no unrequested
audio/Sight/texture inputs, exact filter bypass at Mix zero, and translucent
alpha preservation. This is not a 4K frame-rate benchmark, cross-platform
qualification, or a live broadcast test.
