# Astral Optics

Six independently authored native effects based on Mat's supplied particle
swarm concept brief (December 2026). The four supplied GLSL implementations
were treated as visual/parameter specifications, not vendored code. The two
blueprints were developed as native effects. No external assets required.

Select the effects by their display names in the hypershader source or filter
picker. These are normal library entries, not a separate runtime.

| Lane | Effect | Method | Standard work per pixel |
| --- | --- | --- | --- |
| Source | Celestial Gimbal Caustics | Folded 13:8 toroidal filament field, three inclined ring bands, cubic breath, moving ticks | Up to 56 volume samples |
| Source | Systolic Shell Interference | Three algebraic heart contours, phase-lagged eighth-power pulse, approximate contour distance and refraction | Three layers |
| Source | Helical Moiré Biopolymer | Twisted antipodal rails and periodic bridges, moving 4:5 color phase | 40 volume samples |
| Filter | Morphic Breathe Swarm | Sobel edge-driven displacement, golden-angle highlight gather and additive light | 22 input samples |
| Filter | Systolic Glass & Rim Caustics | Luminance-warped radial waves, tangent blur, spectral split and rim light | 20 input samples |
| Filter | Armillary Orbital Slicer | Three projected elliptical lens bands with directional highlight gathering | Up to 36 input samples |

The heart field is an approximate algebraic distance rather than an exact
Euclidean SDF. The two volume effects use fixed, step-length-weighted
integration. Filters sample associated input and produce straight Draw
output, preserving center alpha. At Mix zero they return straight source
color immediately. They are artistic SDR-oriented effects, not HDR color
management or physically exact optics. Pointer interaction, source-particle
identity and exact visual equivalence to the Three.js simulation are not
implemented. Time is the host time without an arbitrary periodic reset.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature
recipe. Subtle and Extreme are manual settings recipes (not separate
dropdown entries). On effects with Quality, choose 0 for Low, 1 for
Standard, 2 for High; defaults are Standard.

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Gimbal | Breathe Speed, Breathe Amount, Scintillation Speed, Glow Density, Palette Shift, Exposure | .08, .18, 2.5, .72, .05, .95 | .14, .38, 4.5, 1, 0, 1.05 | .32, .78, 9.5, 1.55, .42, 1.25 |
| Heart | Pulse Rate, Shell Phase Lag, Moiré Intensity, Refraction, Core Bloom, Exposure | 1.8, .65, .25, .03, .8, .92 | 2.8, .8, .55, .06, 1.1, 1 | 4.8, 1.45, 1.05, .13, 1.65, 1.15 |
| Helix | Twist, Rotation Speed, Rung Spacing, Energy Travel Speed, Glow Density, Exposure | .45, .25, .8, .65, .65, .85 | .7, .5, .65, 1.4, 1, 1 | 1.2, .9, .4, 3.5, 1.6, 1.2 |
| Swarm | Mix, Breathe Speed, Swarm Radius, Highlight Threshold, Scintillation, Astral Tint, Bloom Gain | .65, .12, 11, .58, .35, .15, .65 | 1, .22, 18, .42, .65, .28, .95 | 1, .45, 36, .24, .95, .58, 1.65 |
| Glass | Mix, Pulse Rate, Refraction, Glass Blur, Glass Saturation, Rim Strength, Spectral Dispersion | .7, 1.6, 5, 3.5, 1.25, .28, .18 | 1, 2.4, 10, 6.5, 1.5, .48, .42 | 1, 4.2, 22, 11.5, 1.85, .92, .88 |
| Orbit | Mix, Orbit Speed, Ring Width, Streak Radius, Highlight Threshold, Streak Gain | .65, .15, .02, 12, .65, .65 | 1, .32, .035, 26, .45, 1.2 | 1, .75, .07, 52, .25, 2.4 |

## Native qualification

Run the real module on synthetic fixtures:

    bash scripts/verify-shipped-shaders.sh MODULE DATA --astral

For a suitable existing physical GPU X display, add
`HS_TEST_HARDWARE_GL=1` and inspect the adapter line.

The focused suite requires six entries, native compilation, actual pixel
readback, visible animation, correct source/filter classification, no
unrequested audio/Sight/texture inputs, filter bypass and translucent alpha
preservation. This is not a 4K frame-rate benchmark, visual parity test,
cross-platform qualification or a live broadcast test.


## Showcase previews

The OBS plugin starter's native visual showcase runner (revision
23476be) captured the installed module on an isolated libobs instance
using the physical NVIDIA RTX 2070 SUPER. Six shader stills are stored
under the standard SHA-256-keyed preview names in the shader library.
A 640x360, 90-frame native capture per effect was encoded into a
45-frame, three-second animated WebP for local review. Sources used a
synthetic color-bar fixture (unused by the generators); filters used a
generated dark optical scene with moving luminous detail and a dry
baseline. The contact sheets were visually inspected. Each shader
loaded successfully and its pixels differed from the baseline.

The stills are catalog assets, not synthetic render approximations.
The animated gallery, inputs, manifests and logs are retained locally
outside Git. The generic runner emitted a missing UI task handler
warning during shader loading but completed each native capture and
shutdown. These are visual previews, not performance or live GUI
qualification. The shader catalog currently consumes PNG stills, not
animated WebPs.
