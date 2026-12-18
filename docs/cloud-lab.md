# Cloud Lab

Six independently authored native single-pass OBS effects inspired by
real-time volumetric sky tomography and analytic airflow (Section Z ellipsoid
cutaways, mesocyclone standing waves, stacked Beer-Lambert transmittance slabs,
crepuscular sun-gate shafts, anisotropic shear/erosion drift and iso-density
luminance scanning). No external textures, browser runtime or fluid-solver
dependencies are required.

Select the effects by their display names in the hypershader source or filter
picker.

| Lane | Effect | File | Method | Standard work per pixel |
| --- | --- | --- | --- | --- |
| Source | Tomographic Section Z | `source.cloudlab_section_z.effect` | 5 smooth-min ellipsoids carved by 3-octave gyroid FBM, clipped by a sweeping Z-plane with iso-contours and Beer-Lambert raymarch | Up to 44 volume steps (Quality=1) |
| Source | Mesocyclone Standing Wave | `source.cloudlab_mesocyclone.effect` | Analytic shear/swirl/updraft domain warp over lenticular wave strata with dual-lobe Henyey-Greenstein scattering | Up to 40 volume steps (Quality=1) |
| Source | Radiance Transmittance Ledger | `source.cloudlab_transmittance.effect` | 8 stacked horizontal optical slabs tracking accumulated Beer-Lambert transmittance, caustic shafts and interference rims | 8 analytic slabs (0 taps) |
| Filter | Crepuscular Sun-Gate Shafts | `filter.cloudlab_sun_gate.effect` | Jittered radial transmittance march from pixel toward screen-space sun anchor with Beer-Lambert occluder decay and Mie tint | 21 input samples (Quality=1) |
| Filter | Anisotropic Shear & Erosion Drift | `filter.cloudlab_shear_erosion.effect` | 4-tap central-difference edge detector driving 6-tap exponential vapor drift along analytic wind shear, updraft and curl | 11 input samples |
| Filter | Iso-Density Section Z Scanner | `filter.cloudlab_iso_scanner.effect` | 5-tap smoothed luminance mapped to virtual cloud altitude, sliced by a sweeping band with quantized backlit strata and optional Compare split | 5 input samples |

Filters sample associated input via `hs_feedback_straight`, produce straight
Draw output, preserve center alpha, and short-circuit to straight source color
at Mix zero. Sources apply ACES filmic tone mapping, gamma encoding and
interleaved gradient noise dithering to suppress 8-bit banding. Time wraps
modulo 600 seconds to avoid long-session floating-point precision drift.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature recipe.
Subtle and Extreme are manual recipes (not separate dropdown entries). On
effects with Quality, choose 0 for Low, 1 for Standard, or 2 for High.

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Section Z | Cloud Density, Erosion, Section Z Speed, Sun Azimuth, Exposure, Quality | .95, .30, .18, .45, .95, 1 | 1.35, .42, .35, .65, 1.05, 1 | 2.20, .68, .85, 1.35, 1.25, 2 |
| Mesocyclone | Swirl, Wind Shear, Updraft, Wave Strata, Atmospheric Haze, Quality | 1.40, .25, .30, 3.0, .20, 1 | 2.60, .45, .55, 4.5, .28, 1 | 4.40, .95, 1.15, 7.0, .50, 2 |
| Transmittance | Optical Depth, Sun Sweep Speed, Shaft Intensity, Slab Turbulence, Exposure | .70, .16, .55, .50, .95 | 1.05, .32, .95, .85, 1.05 | 1.90, .75, 1.65, 1.50, 1.25 |
| Sun-Gate Shafts | Mix, Shaft Intensity, Sun-Gate Threshold, Ray Length, Sun Azimuth, Sun Elevation, Quality | .65, .45, .70, .60, .75, .82, 1 | 1, .85, .58, .78, .72, .78, 1 | 1, 1.65, .38, 1.05, .50, .65, 2 |
| Shear & Erosion | Mix, Wind Shear, Updraft, Edge Erosion, Silver-Lining Rim | .55, .012, .006, .90, .18 | 1, .022, .014, 1.35, .32 | 1, .052, .032, 2.40, .65 |
| Iso-Density Scan | Mix, Scan Speed, Slice Band Width, Iso-Density Strata, Voxel Grid, Compare Split | .60, .20, .06, 6, .15, 0 | 1, .42, .085, 8, .35, 0 | 1, .95, .14, 14, .70, 0 |

## Native qualification

Run the focused native suite against a built module and data directory:

```sh
bash scripts/verify-shipped-shaders.sh build-rs/hypershader.so data --cloudlab
```

For an available physical GPU X display, set `HS_TEST_HARDWARE_GL=1` and check
the adapter line.

The focused suite checks all six entries for native compilation, control
property registration, actual pixel readback, visible animation on the three
generators, correct source/filter classification, no unrequested
audio/Sight/texture inputs, exact filter bypass at Mix zero, and translucent
alpha preservation. This is not a 4K frame-rate benchmark, cross-platform
qualification, or a live broadcast test.
