# Taiko — hardware-inspired shader collection

Six native, single-pass hypershader effects inspired by the supplied
card::taiko design report (four implementation concepts and two
architectural blueprints). Independently authored OBS effects, not
firmware, beatmap playback, hardware communication, imported PCB files,
or an embedded Shadertoy runtime. Project hardware facts in this
description are from the user's brief, not a separate firmware audit.

Use the **Taiko -** prefix in the shader picker. Choose the first three
as sources, the last three as video filters. All controls are exposed
native parameters rather than preprocessor constants.

| Effect | Role | Mechanism |
| --- | --- | --- |
| Capacitive Drum Resonance | Source | Split Don inner pads, Kat annular rims, four damped strike envelopes and brushed copper |
| Timing Window Caustics | Source | Scrolling note/capsule lane, left-offset double-ring receptor and golden convergence |
| SPI1 Bus Arbiter Lattice | Source | Stylized two-layer octilinear traces, vias and alternating display/audio packet phases |
| DMA Strip and RGB565 | Filter | Virtual 170-row strip addressing, luminance-triggered shear, ordered gradient-noise dithering and Sobel contours |
| Percussive Structure Tensor | Filter | Local three-gradient tensor, coherent tangent displacement and red/cyan fringe |
| Capacitive Touch Field Relief | Filter | Two-scale cross blur difference, luminance-gradient normals, copper/dielectric palette and threshold contour |

The clocks simulate rhythmic activity. They are not synced to real
osu! hits, audio capture or a physical SPI bus. The bus packet speed
ratio is illustrative (10:1); the lattice is not a PCB routing model.

## Suggested starting presets

Values are in the order listed in the native filter/source controls,
identified by name below. Defaults are the signature settings.

| Effect | Controls | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Resonance | Tempo / wave / gap / sheen / damping | .85 / .35 / .60 / .50 / 4.50 | 1.35 / .65 / 1.10 / .75 / 3.20 | 2.60 / 1.35 / 2.20 / 1.25 / 1.60 |
| Caustics | Scroll / tightness / caustic / lens / track | .70 / .40 / .60 / .06 / .35 | 1.15 / .65 / 1.20 / .14 / .55 | 2.40 / .95 / 2.30 / .30 / 1.10 |
| Bus lattice | Rate / density / width / glow / back layer | .5 / 5 / .020 / .65 / .45 | 1 / 7 / .025 / 1.25 / .65 | 2 / 12 / .045 / 2.5 / .90 |
| RGB565 | Mix / rows / shear / outline / quantization | .65 / 10 / .004 / .30 / .50 | 1 / 10 / .012 / .65 / .85 | 1 / 6 / .038 / 1.35 / 1 |
| Tensor | Mix / warp / pulse / dispersion / coherence | .70 / .008 / 1.40 / .25 / .40 | 1 / .018 / 2.20 / .45 / .25 | 1 / .045 / 4.50 / 1.25 / .10 |
| Relief | Mix / relief / radius / threshold / glow / sheen | .6 / 1 / 2 / .4 / .35 / .5 | 1 / 2 / 2 / .4 / .75 / .85 | 1 / 4 / 5 / .45 / 1.5 / 1.6 |

RGB565 and Tensor intentionally distort footage, unlike appearance-only
finishing filters. Set DMA Shear or Warp Strength to zero to suppress
geometric displacement; set Effect Mix to zero for dry passthrough.
Translucent pixels are deliberately left unprocessed to preserve
associated RGB and coverage in OBS's final blend. Opaque pixels whose
displaced samples have translucent alpha fall back to the source.

## Implementation choices

The report's per-pixel hit flash was changed to an independent receptor
cell calculation, so light convergence is spatially consistent. A
single-gradient outer-product tensor is rank one and cannot distinguish
crossings from coherent edges; the port averages three neighboring
gradient products. That increases the sampling cost relative to the
brief. Reversed smoothstep edges were replaced by ordered edges and
explicit complements. The relief is a compact cross-kernel approximation,
not an exact Gaussian pyramid. All six use bounded single-pass work;
the timing source evaluates five neighboring cells. No measured universal
60 fps, mobile, 4K or HDR claim is made.

## Native verification

Run the collection in an isolated OBS session:

    scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data --taiko

The shipped catalog regression verifies all six role/compile/render
contracts, all 31 exposed scalar controls, changed opaque output for the
filters, and exact zero-mix output and alpha preservation including the
semi-transparent fixture. This is pixel/loader qualification, not a
real-hardware timing or GPU-budget measurement.

The six-effect regression passed both Mesa software OpenGL and NVIDIA
RTX 2070 SUPER OpenGL, using isolated libobs sessions at 160×96. The
release source-export and shared CI contract tests also passed. Hosted
CI, high-resolution performance and live OBS installation are not yet
qualified.
