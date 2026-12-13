# Foundry — typographic shader collection

Six independent native HyperShader implementations inspired by the
user-supplied fontgarden/img2bez shader translation. The shader concepts
are visual analogies to the tracing pipeline, not a port of its Rust
library, actual cubic fitting, UFO/GLIF generation, or a guarantee of G2
continuity. No font, glyph asset, upstream code or third-party runtime is
imported.

Search **Foundry -** in the shader picker.

| Effect | Role | Appearance |
| --- | --- | --- |
| Extrema and G2 Handle Lattice | Source | Five breathing implicit lobes, cardinal contour markers, blue curvature combs and drafting paper |
| Dyadic Grid Harmonics | Source | Continuous, coarse and fine scalar fields, with warm deviation highlights |
| Variable Master Designspace | Source | Weight/contrast interpolation of a common implicit bowl/stem form, ten overlapping contour slices and anchors |
| Sub-Pixel Iso-Contour Tracer | Filter | Gradient-distance luminance contours, curvature highlights and cardinal markers |
| Anisotropic G2 Harmonizer | Filter | Coherence-gated tangent smoothing, cross-edge crisping and a Euclidean RGB deviation cap |
| Dyadic Quantized Lithograph | Filter | Edge-gated coarse/fine sampling and four-tone Bayer-dithered ink |

## Suggested control values

These are manual starting points, not separate shipped preset files.
Signature settings are the native defaults.

| Effect | Control order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Extrema | Speed / smoothness / comb / grid / paper | .20 / .32 / .10 / 12 / 1 | .35 / .28 / .18 / 16 / 0 | .85 / .12 / .40 / 24 / 0 |
| Dyadic | Speed / coarse / budget / frequency | .15 / 6 / .35 / 3.5 | .28 / 8 / .25 / 5 | .65 / 14 / .12 / 8 |
| Masters | Speed / weight / contrast / motion / ribbon | .15 / .35 / .4 / .35 / .5 | .3 / .5 / .5 / .8 / .7 | .8 / .7 / .8 / 1 / 1 |
| Tracer | Mix / levels / width / corner / wash | .45 / 2 / .85 / 1.5 / .8 | 1 / 3 / 1.15 / 2.4 / .32 | 1 / 5 / 1.6 / 4.2 / .05 |
| Harmonizer | Mix / radius / deviation / crisp | .65 / 1.4 / .10 / .20 | 1 / 2.2 / .18 / .35 | 1 / 4 / .40 / .70 |
| Lithograph | Mix / coarse / fine / threshold / dither / ink | .65 / 6 / 2 / .5 / .25 / .6 | 1 / 8 / 2 / .35 / .5 / .85 | 1 / 16 / 4 / .2 / 1 / 1 |

## Native implementation differences

The extrema shader estimates isophote curvature from a nine-sample
finite-difference Hessian, rather than repeatedly differentiating a
normalized gradient. It draws local cardinal markers, not fitted
Bézier control points. The harmonizer averages three spatially distinct
gradient outer products, so coherence is not artificially one on all
nonzero gradients. The coherence gate also limits the tangent smoothing
itself, not just the sharpening term. The iso-contour distance uses
pixel-unit derivatives, and reversed smoothstep boundaries are replaced
with ordered intervals. The lithograph intentionally changes spatial
sampling. The masters source uses ten parameterized implicit slices
with direct RGB palette interpolation, not variable-font masters or
OKLab interpolation.

All three filters preserve alpha and use exact dry bypass. Translucent
source pixels remain unprocessed to preserve OBS blending; the
harmonizer ignores translucent neighboring taps. Its deviation cap is
in normalized RGB units, not a geometric Hausdorff-distance or
perceptual color bound. The dyadic source's deviation is a scalar-field
difference, not a vector-fitting error metric. All six are single-pass
with bounded work; the harmonizer costs more taps than the brief's
single-gradient estimate. No universal frame-rate or HDR claim.

## Verification

    scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data --foundry

The native test checks six role/compile/render contracts, 29 exposed
scalar controls, all three exact zero-mix and alpha paths, and the
harmonizer's .02 RGB deviation budget (with a 2/255 readback tolerance).
The tests use a deterministic 160x96 fixture in isolated OBS, not a
performance benchmark.

The targeted native regression passed on Mesa software OpenGL and
NVIDIA RTX 2070 SUPER OpenGL, including the RGB deviation test on both
drivers. Taiko's six-effect regression also passed on NVIDIA after
the shared test changes. Local source-export and shared CI contract
checks passed. Full catalog, hosted CI, HDR and high-resolution
performance remain unqualified.
