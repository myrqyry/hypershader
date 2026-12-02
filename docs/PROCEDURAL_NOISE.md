# Procedural noise

Inspired by [FastNoise2](https://github.com/Auburn/FastNoise2)'s composable
noise fields. This is an independent native GPU implementation, not a
FastNoise2 port or linked dependency.

**Noise Atelier** is a source shader. Select a 4D fractal, ridged 4D
fractal, 2D cellular distance or 3D fractal field. Adjust scale, octaves
(1–5), seed offset, domain warp, Z/W slices and evolution speed. Use
grayscale for a field or the editable three-color palette for a material.
Set speed to zero for a reproducible still image. Cellular uses a fixed
3x3 feature neighborhood; Z/W can translate and warp that field, not
change its dimensionality. With warp off, 3D ignores W. With warp on,
the shared 4D warp can introduce W variation into the 3D field.

Shader authors can include ../../stdlib/procedural_noise.glsl directly:
hs_noise3, hs_noise4, hs_fractal3, hs_fractal4, hs_cellular2 and
hs_domain_warp4. These use quintic-smoothed lattice value noise,
bounded octaves, normalized amplitude and a bounded feature jitter.
No CPU buffer generation, image uploads, history or external inputs.
The original noise.glsl and its 2D-slice fbm overload are deliberately
unchanged; existing effects retain their behavior.

Native pixel tests exercise dimensional independence, ridged/cellular
selection, domain warp, octave and seed changes, fixed-slice repeatability,
and mean absolute 8-bit red-channel change across a Z lattice boundary
(.999 to 1.001): 0.077 code values on the tested software GL backend.
This is not a physical GPU throughput measurement, strict cross-device
floating-point reproducibility guarantee or seamless tiling promise.

## Follow-up

FastNoise2 itself uses CPU SIMD and MIT-licensed FastSIMD. The upstream
CMake pin inspected was f7e9ce6fca475731c0a3c115ec29dcfd36886b2a for
FastSIMD. A future optional CPU generator should use pinned versions,
preserve license notices, audit build flags (including upstream disabling
stack protection in its dispatch target), bound graph depth/octaves,
dimensions and memory, and generate off the render thread with
latest-request cancellation and retained last-valid texture. No CPU
generator, GPU graph compiler, or sibling-project integration is included
in this slice.
