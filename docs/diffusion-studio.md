# Diffusion Studio

Two independently implemented native effects inspired by
[DiffusionCurveRenderer](https://github.com/berkbavas/DiffusionCurveRenderer).
No Windows-specific UI, assets or code from that renderer were imported.

## Chromatic Ribbons (source)

Four animated cubic Bézier curves are approximated by 16 segments apiece.
For each pixel, the closest segment determines distance, side and curve
parameter; two independent cosine color ramps are blended across a soft
boundary and inverse-distance weights blend contributions from all four
curves. This is analytic reconstruction, not a PDE solver. Named native
multipass graphs are currently filter-only.

Controls: speed, curvature, spacing, hue, color spread, boundary softness,
and curve ink.

## Diffusion Paint (filter)

Eight transient RGBA16F GPU passes, with no previous-frame dependency:

1. Quarter-size RGB guide, alpha constraint mask. Detect color/alpha edges
   from cardinal neighbors and add sparse grid anchors.
2. Eighth-size coarse guide, prioritizing constrained samples when present.
3. Two coarse guided relaxation passes.
4. Bilinear lift to quarter size; reimpose all original fine constraints.
5. Three fine guided relaxation passes.

Each unconstrained cell averages its current value with four neighbors,
using nonnegative weights exp2(-edge_stop * squared guide RGB difference)
and adjustable relaxation. A constrained cell returns its guide exactly.
The final Draw upsamples the field, optionally restores high-frequency
edge detail, and mixes with the source. Nonopaque source centers and zero
mix pass through; the full-resolution output preserves source alpha.
The internal alpha channel denotes a fixed-point mask, not coverage.
Color reconstruction near mixed opaque/transparent boundaries may still
sample neighboring colors. This finite-iteration, two-level approximation
is not a converged Laplace solve, extracted editable Bézier contours, or
an exact reproduction of the upstream renderer.

Controls: effect mix, edge constraint threshold, anchor spacing, guide
edge stop, relaxation, contour detail, diagnostics. Diagnostic modes:
0 final, 1 mask, 2 quarter-size field, 3 original guide. The diagnostics
sample explicit texel centers, avoiding point/linear sampler aliasing.
The shader uses explicit texture bindings in each pass because native
libobs OpenGL effect translation does not lower texture-parameter Sample
calls reliably.

## Verification

Run the existing native audit with the module and data arguments followed
by --diffusion; the regular shipped catalog audit also includes both.
The independent source probe is:

    bash scripts/verify-latent-gpu.sh diffusion

Both Mesa llvmpipe and RTX 2070 SUPER passed real OBS module renders,
all seven source control responses and time animation, filter control
responses, constant-color preservation, alpha and exact dry. The
160x96 filter fixture has 40x24 fine cells. Mesa: 835 constrained cells,
125 unconstrained, 32 unconstrained changed by >5 bytes, zero fixed-point
violations (one-byte tolerance). RTX: 844 constrained, 116 unconstrained,
33 changed, zero violations. Point-sampling ties differ between drivers.
These tests validate the finite solver and controls, not image quality
on arbitrary scenes or convergence. No full-resolution performance,
visual review or non-Linux qualification. The source and filter are
not installed by this checkpoint.

Remaining: dedicated Liquid Pigment source and Chromatic Contours
filter/preset, editable vectorization/import, source multipass support.
