# Christmas Simulator 3D

Six independently authored native single-pass OBS effects inspired by
[Christmas Simulator 3D — Benj Edwards Presents](https://bxfoundry.com/xmas_simulator/)
(orbital toy-train telemetry and braking bloom, catadioptric bauble optics,
six-biome vertical snowglobe parallax, incandescent Vogel-disk halation,
miniature diorama tilt-shift with cab-speed drag, and frost-crystal thermal
melt). No external textures, 3D meshes, or third-party shader runtimes are
required.

Select the effects by their display names in the hypershader source or filter
picker.

| Lane | Effect | File | Method | Standard work per pixel |
| --- | --- | --- | --- | --- |
| Source | Trackside Telemetry & Orbital Loop | `source.xmas_trackside_loop.effect` | Elliptical polar rail SDF, sleeper repetition, periodic throttle/brake kinematics, emerald station zones and Doppler headlamp/brake bloom | Analytical (0 taps) |
| Source | Catadioptric Bauble Diorama | `source.xmas_bauble_diorama.effect` | Analytic sphere ray-intersection, Schlick Fresnel, IOR refraction and morphing warm-hearth / alpine-night bokeh environment | Analytical (0 taps) |
| Source | Six-Biome Parallax Snowglobe | `source.xmas_snowglobe_biomes.effect` | Vertical camera-elevation glide across city windows, alpine ridges, pine silhouettes, hearth glow, snowfall layers and glass rim | Analytical (0 taps) |
| Filter | Incandescent Bauble Halation | `filter.xmas_hearth_halation.effect` | 16-tap pixel-stable golden-angle Vogel-disk soft-knee highlight halation with alpine-indigo shadow to tungsten-highlight split-toning | 17 input samples |
| Filter | Diorama Tilt-Shift & Cab Drag | `filter.xmas_diorama_tiltshift.effect` | Focal-band micro-contrast unsharp mask outside the band, 12-tap Vogel-disk tilt-shift bokeh and radial cab-velocity drag | 5–13 input samples |
| Filter | Frosted Windowpane Thermal Melt | `filter.xmas_frost_melt.effect` | Luminance-driven thermal melt mask over a 3x3 Voronoi frost-crystal normal field with refracted sampling and rim catchlights | 3 input samples |

Filters sample associated input via `hs_feedback_straight`, produce straight
Draw output, preserve center alpha, and short-circuit to straight source color
at Mix zero. Incandescent Halation thresholds straight highlight
color, weights scattered light by source coverage, and uses a fixed
per-pixel sampling rotation; a fixed input does not change as host
time advances. Sources wrap time modulo 600 seconds to prevent long-session
precision drift.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature recipe.
Subtle and Extreme are manual recipes (not separate dropdown entries).

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Trackside Telemetry | Orbit Speed, Track Radius, Brake Bloom, Headlamp Cone, Sleeper Count | .35, .34, .70, .65, 48 | .55, .34, 1.15, .85, 56 | 1.25, .38, 2.10, 1.35, 72 |
| Catadioptric Bauble | Bauble Radius, Biome Morph Speed, Glass IOR, Bokeh Intensity, Tint Hue, Tint Absorption | .34, .12, 1.35, .70, .05, .35 | .36, .22, 1.48, 1.00, .02, .82 | .40, .55, 1.72, 1.55, .38, .95 |
| Six-Biome Snowglobe | Elevation Float Speed, Snowfall Density, Globe Radius, Hearth Glow, High-Rise Bokeh | .12, .45, .42, .65, .50 | .22, .85, .44, 1.00, .90 | .50, 1.35, .46, 1.40, 1.35 |
| Incandescent Halation | Mix, Bloom Threshold, Halation Radius, Bloom Strength, Hearth Split-Tone | .65, .72, .014, .55, .20 | 1, .62, .022, .85, .35 | 1, .42, .038, 1.45, .60 |
| Diorama Tilt-Shift | Mix, Focal Plane Y, Focus Band Width, Tilt-Shift Blur, Cab Speed Drag, Diorama Pop | .75, .50, .18, .012, .15, .15 | 1, .48, .14, .018, .35, .25 | 1, .45, .08, .030, .85, .40 |
| Frosted Thermal Melt | Mix, Thermal Melt Threshold, Crystal Cell Scale, Frost Refraction, Melt Rim Catchlight | .65, .24, 16, .012, .35 | 1, .38, 22, .024, .65 | 1, .58, 36, .045, 1.20 |

## Native qualification

Run the focused native suite against a built module and data directory:

```sh
bash scripts/verify-shipped-shaders.sh build-rs/hypershader.so data --xmas
```

For an available physical GPU X display, set `HS_TEST_HARDWARE_GL=1` and check
the adapter line.

The focused suite checks all six entries for native compilation, visible
control registration, actual pixel readback, visible animation on the three
generators, correct source/filter classification, no unrequested
audio/Sight/texture inputs, exact filter bypass at Mix zero, and translucent
alpha preservation and exact stationary-input halation repeatability. This is not a 4K frame-rate benchmark, cross-platform
qualification, or a live broadcast test.
