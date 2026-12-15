# Cel Atelier

Six original native hypershader effects inspired by the supplied
Anime4K GAN modernization report. They do not require Anime4K weights,
mpv, a WebGL host or downloaded model assets. No learned network is
executed, no 4x output resizing occurs, and matching the quality of a
trained Anime4K upscaler is not claimed.

| Effect | Role | Controls |
| --- | --- | ---: |
| CReLU Polarity Lattice | Source | 10 |
| DenseNet Residual Cascade | Source | 10 |
| Sub-Pixel 4x Tapestry | Source | 9 |
| Residual Line Reconstructor | Filter | 9 |
| CReLU Dual-Phase Cel and Ink | Filter | 10 |
| Tensor-Flow Anisotropic Smear | Filter | 9 |

## Algorithms and controls

Polarity Lattice contracts four harmonic channels and rectifies the
positive and negative branches separately. Speed, lattice scale, branch
contrast, sharpness, warp, grid, hue, balance, glow and exposure are
adjustable.

Residual Cascade accumulates two to five value-noise layers with feedback
through coordinates, not previous video frames. Screen-space derivatives
provide the lighting gradient from a single cascade evaluation per
fragment rather than three separate evaluations. Scale, persistence,
layer count, contour density, warp, drift, ink, hue, rim glow and
exposure are adjustable. Tapestry performs up to three adaptive quadtree
subdivisions; it is a procedural tile pattern, not subpixel neural
reconstruction. Its controls include density threshold behavior,
depth, bevel and moire phase.

Residual Line Reconstructor fetches the center and eight neighbors,
uses four quadrant gradient products for the structure tensor, and
combines the directional Hessian and isotropic Laplacian. Dark and
bright residuals have separate gains. The local gamut clamp defaults
to 1 (full); this bounds RGB to the sampled neighborhood. Lowering
the clamp relaxes that bound. The radius is in pixels, the maximum
residual is bounded, and flat colors retain the input. It leaves
opaque pixels already at a local extremum unchanged under full clamp.

Dual-Phase Cel and Ink uses the same nine-sample patch, a Gaussian
mean, signed high-pass components, a soft luminance quantizer and
tensor-directed edge preservation. Tensor-Flow uses the patch and
eight additional samples along the locally estimated tangent (17
texture samples including the center). Color/range rejection and
stopping at a rejected sampled point constrain bleeding; a long
sample spacing can still miss thin boundaries. This is spatial
tangent integration, not temporal optical flow or a guarantee of
zero cross-edge bleeding. Reduce stroke length and color tolerance
for more conservative treatment.

All filters return the original image at zero mix, preserve alpha and
bypass translucent center pixels. The neighborhood substitutes the
center RGB for nonopaque neighbors. No background geometry warp is
applied, although both stylization filters blend nearby colors.

## Manual starting values

| Filter | Subtle | Signature | Experimental |
| --- | --- | --- | --- |
| Residual | mix .75, strength .65, ink .10, clamp 1 | defaults | strength 2.1, ink .6, clamp .85 |
| Cel and Ink | mix .45, bands 7, ink .55, rim .2 | defaults | bands 3, ink 1.35, rim .95 |
| Tensor-Flow | mix .5, length 3, tolerance .06 | defaults | length 14, tolerance .2, pigment 1.25 |

These are suggested manual settings, not packaged preset files.

## Qualification

    bash scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data --cel
    bash scripts/verify-latent-gpu.sh cel

The six native plugin render contracts, 57 control-property declarations,
three exact zero-mix and alpha paths passed on Mesa with the newer local
hypershader module. The ordinary ramp/checkerboard fixture remained
unchanged by the bounded residual, so a separate softened-edge fixture
requires measurable enhancement (9,120 pixels changed in the 160x96
test), zero local overshoot beyond one byte of rounding, and exact dry
output. The independent 128x96 libobs probe checks all parameter endpoints,
three source animation responses, residual flat-color invariance and
per-channel neighborhood bounds. The probe is shared with Latent Studio.
All 57 control-response checks, source animation checks, and residual
bounds/flat-color checks passed independently on Mesa llvmpipe and
NVIDIA RTX 2070 SUPER. See local Windows-storage logs for details.

These are synthetic pixel tests, not subjective visual equivalence,
full-resolution throughput, training, or learned upscaling qualification.


## Angle-free residual projection

For a symmetric structure tensor J, the principal eigenvector projector
has a closed form. Combining its Hessian projection with the isotropic
average using the existing coherence weight cancels the eigenvector:

    trace = max(Jxx + Jyy, 1e-5)
    iso = (Hxx + Hyy) / 2
    lap = iso + ((Jxx-Jyy)*(Hxx-Hyy)/2 + 2*Jxy*Hxy)/trace

This removes atan2, sin and cos from the projection, shares the nine
luminance evaluations, and avoids the prior artificial orientation bias
near degenerate gradients. The original strength, polarity, edge
threshold, range clamp and alpha behavior are retained. Coherence is
clamped to [0,1] against floating-point roundoff. The eigenvector-free
expression is valid for this coherence-weighted projection, not a
general replacement for filters that sample along a tangent.

A Wolfram symbolic calculation confirmed equivalence with the unbiased
eigenvector form, including the guarded denominator and isotropic limit.
The independent Python check covers 20,000 deterministic positive
semidefinite tensors and arbitrary symmetric Hessians plus exact axes,
diagonals and zero cases; maximum double-precision error 8.88e-16.
The check runs with the Cel GPU probe in shared CI.

On the local RTX 2070 SUPER, direct native libobs GPU timer queries
(20 samples per configuration, alternating old/new after warmup) gave:

| Size | Settings/fixture | Previous ms | Direct ms |
| --- | --- | ---: | ---: |
| 1280x720 | Default, color pattern | .05654 | .05406 |
| 1280x720 | Extreme, soft grayscale | .05245 | .05120 |
| 1920x1080 | Default, color pattern | .11706 | .11293 |
| 1920x1080 | Extreme, soft grayscale | .11512 | .11149 |

Default pixels were byte-identical at both resolutions; extreme settings
differed by at most one byte (mean absolute difference approximately
0.000515 byte per channel including alpha at 1080p). These measurements
cover a single native draw, not capture, conversion, render contention,
OBS end-to-end FPS or other GPUs. No fixed speedup is promised.

Reproduce against the previous implementation:

    old=$(mktemp)
    git show 44b0c96:data/shaders/root/filter.cel_residual.effect > "$old"
    bash scripts/benchmark-cel-tensor.sh "$old"
    rm "$old"

The benchmark takes an explicit previous shader file so it can also
be used with exported source packages when a baseline is supplied.


## Stable directional sampling axes

Tensor-Flow genuinely needs an axis for its texture lookups. It now
uses a stable half-angle reconstruction from the biased tensor pair
(a,b) = (Jxx-Jyy+1e-6, 2*Jxy), instead of atan2 followed by sin/cos.
For r = sqrt(a*a+b*b), the larger component is
sqrt((1+abs(a)/r)/2), and the smaller is b/(2*r*major). Choose the
component order according to the sign of a. The zero pair falls back
to (1,0). The axis can reverse sign, which swaps the two symmetric rays
without changing their mathematical result. The existing orientation
bias is retained for visual compatibility; this is not a new
orientation estimator.

Tensor-Flow also compares squared color distances to a squared
threshold, computes the reciprocal variance and UV step once, and
returns dry output before the ray samples when its coherence/magnitude
gate is zero. The range kernel, per-ray stop conditions, alpha,
controls and dry behavior are unchanged. Latent Studio's symmetric
Skip-Bridge reuses the same half-angle calculation and center
luminance. See [Latent Studio](latent-studio.md).

The independent axis regression tests 30,000 deterministic pairs over
a wide magnitude range, comparing unit-vector outer products to the
trigonometric reference, plus axis-aligned and degenerate cases.
Maximum double-precision projector error: 3.33e-16.

Isolated 1920x1080 RTX 2070 SUPER GPU timer medians, 20 alternating
samples per configuration after warmup:

| Filter | Configuration | Before ms | After ms | Maximum byte error |
| --- | --- | ---: | ---: | ---: |
| Tensor-Flow | Default | .21821 | .20890 | 1 |
| Tensor-Flow | Extreme | .21725 | .20522 | 1 |
| Skip-Bridge | Default | .20275 | .19866 | 1 |
| Skip-Bridge | Extreme | .20070 | .19661 | 1 |

The changed byte counts were 21, 78, 4 and 13 respectively out of
8,294,400 bytes per RGBA frame. Timing excludes source capture and
readback and does not establish end-to-end FPS. One-sided displacement
in Latent Critic and Taiko Tensor Warp is deliberately unchanged
because axis sign affects their output.

The previous shader and an optional candidate file can be passed to
the existing benchmark-cel-tensor.sh wrapper; the candidate basename
selects the residual, flow or skip-bridge parameter profile.
