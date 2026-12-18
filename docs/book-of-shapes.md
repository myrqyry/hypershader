# Book of Shapes

Six independently authored native single-pass OBS effects inspired by
generative SVG pen-plotter studies (gravity-lensed lattices, Truchet weaves,
horizon-occluded pulsar ridges, anisotropic hatch cells, optical lens grids and
tangent-field flow engraving). No external textures, browser runtime or
third-party shader dependencies are required.

Select the effects by their display names in the hypershader source or filter
picker.

| Lane | Effect | File | Method | Standard work per pixel |
| --- | --- | --- | --- | --- |
| Source | Gravity Well Plotter Lattice | `source.shapes_gravity_well.effect` | Three orbiting softened gravitational attractors with `fwidth`-compensated dual grid and equipotential contours | Analytical (0 taps) |
| Source | Quarter-Arc Truchet Weave | `source.shapes_truchet_weave.effect` | Exact quarter-circle ribbon SDFs with traveling 90-degree tile flips and radial plotter hatching | Analytical (0 taps) |
| Source | Bell-Envelope Pulsar Ridges | `source.shapes_pulsar_ridges.effect` | Front-to-back horizon-occluded value-noise ridges under a central Gaussian envelope | 42 ridge layers |
| Filter | Anisotropic Hatch Cell Plotter | `filter.shapes_hatch_cells.effect` | Cell-coherent 3x3 Sobel edge tangent driving 3-tier rotated parallel/cross-hatch pen strokes | 10 input samples |
| Filter | Lens Grid & Cell Shift Reframer | `filter.shapes_lens_grid.effect` | Contrast-reactive plano-convex optical cells with directional UV shift, edge dispersion and etched hairlines | 7 input samples |
| Filter | Flow-Line Vector Engraving | `filter.shapes_flow_engraving.effect` | Two-way Euler streamline advection (LIC) along the image luminance gradient tangent quantized into ink ribbons | Up to 45 input samples (Quality=1) |

Filters sample associated input via `hs_feedback_straight`, produce straight
Draw output, preserve center alpha, and short-circuit to straight source color
at Mix zero. Sources output opaque archival paper and drafting ink palettes.
Time wraps modulo 628.3185 seconds to avoid long-session floating-point drift.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature recipe.
Subtle and Extreme are manual recipes (not separate dropdown entries). On
Flow-Line Vector Engraving, Quality chooses 0 for Low (4 half-steps), 1 for
Standard (6 half-steps), or 2 for High (8 half-steps).

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Gravity Well | Grid Density, Well Strength, Core Softening, Stroke Width, Contour Rings, Orbit Speed | 12, .07, .09, 1, 10, .2 | 14, .14, .055, 1.15, 18, .35 | 22, .28, .025, 1.3, 32, .65 |
| Truchet Weave | Tile Scale, Ribbon Width, Flip Speed, Construction Grid, Hatch Fill | 6, .12, .2, 0, 0 | 7, .17, .45, .25, .65 | 14, .22, .85, .5, .95 |
| Pulsar Ridges | Ridge Count, Ridge Amplitude, Bell Width, Noise Scale, Drift Speed, Stroke Width | 28, .09, .36, 3.6, .18, 1.1 | 42, .14, .3, 4.8, .32, 1.35 | 60, .24, .22, 7.5, .65, 1.75 |
| Hatch Cells | Mix, Cell Count, Hatch Frequency, Ink Weight, Color Carry, Cell Border | .65, 64, 3, .18, .65, 0 | 1, 42, 3.5, .24, .35, .15 | 1, 24, 2.5, .34, 0, .35 |
| Lens Grid | Mix, Grid Count, Lens Power, Cell Shift, Spectral Dispersion, Frame Opacity | .75, 24, .22, .08, .005, .15 | 1, 18, .42, .18, .012, .28 | 1, 10, .75, .45, .03, .45 |
| Flow Engraving | Mix, Line Density, Streamline Step, Ink Contrast, Color Carry, Quality | .7, 72, 1.0, .95, .55, 1 | 1, 56, 1.35, 1.2, .3, 1 | 1, 34, 2.2, 1.75, 0, 2 |

## Native qualification

Run the focused native suite against a built module and data directory:

```sh
bash scripts/verify-shipped-shaders.sh build-rs/hypershader.so data --shapes
```

For an available physical GPU X display, set `HS_TEST_HARDWARE_GL=1` and check
the adapter line.

The focused suite checks all six entries for native compilation, control
property registration, actual pixel readback, visible animation on the three
generators, correct source/filter classification, no unrequested
audio/Sight/texture inputs, exact filter bypass at Mix zero, and translucent
alpha preservation. This is not a 4K frame-rate benchmark, cross-platform
qualification, or a live broadcast test.
