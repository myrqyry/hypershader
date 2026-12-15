# NuMo Studio

Six original native OBS effects inspired by the supplied NuMo9 shader
portfolio. The original design targets GLSL ES 3.00; these are native
libobs effects adapted for the hypershader runtime, with live uniform
controls. They do not emulate NuMo9 or execute its cartridge code.

| Effect | Role | Implementation | Controls |
| --- | --- | --- | ---: |
| Isometric Voxel Automaton | Source | Bounded SDF raymarch, grooved caps, stepped Y-axis rotation, approximate shadow/AO and Bayer grain | 6 |
| Geodesic Portal Manifold | Source | Spherical azimuthal lift, rotating starfields and analytic portal distortion | 6 |
| Kauffman Braided Mosaic | Source | Truchet arc and over/under crossing masks, alternating ribbon colors and analytic pulses | 6 |
| HD2D Relief Relighter | Filter | 9-tap Sobel normals, 8-tap cavity/bright-neighbor estimate and animated directional lighting | 6 |
| Bitplane Bayer and Mold-Drift | Filter | Virtual pixel grid, edge-gated stochastic offsets, RGB332 or RGB555 quantization and contour ink | 6 |
| Mode-7 Geodesic Horizon Warp | Filter | Mirrored perspective remapping, curved animated horizon and nine-tap focus blur | 7 |

The voxel source uses stepped quarter-turns about Y, not the full 48
octahedral isometries. The portal is an analytic visual approximation,
not relativistic ray integration. Braided pulses are analytic, not a
stateful cellular automaton or globally tracked knot topology. Relief
uses luminance-derived cavities rather than actual scene depth/SSAO.
Mold drift does not retain a persistent framebuffer; contour ink after
quantization can leave the nominal RGB palette. Mode-7 uses procedural
horizon motion, not audio or motion analysis. All three filters preserve
source alpha and bypass nonopaque centers and zero mix. Color matching
and output are SDR-oriented.

## Qualification

Run the isolated GPU probe with:

    bash scripts/verify-latent-gpu.sh numo

For the local hardware display:

    HS_LATENT_CURRENT_DISPLAY=1 bash scripts/verify-latent-gpu.sh numo

The shipped-shader audit also accepts --numo. Each source must animate;
each filter must respond to its input, expose its controls, preserve
alpha, and have an exact dry bypass. The 37 control endpoints and actual
native effect renders passed Mesa llvmpipe and/or NVIDIA RTX 2070 SUPER
as recorded in the local tests. The arithmetic Bayer construction was
checked against all 16 entries of the supplied matrix. No visual review
or full-resolution performance qualification has been performed; the
voxel raymarch can be expensive, so do not infer broadcast throughput
from the small validation fixtures.

The two blueprint concepts are implemented as original single-pass
interpretations rather than claiming exact parity with unfinished source.
