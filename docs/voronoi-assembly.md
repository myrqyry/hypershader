# Voronoi Assembly

Select **Voronoi Assembly** in the native hypershader filter catalog.
The first-party effect is a finite radial 3D mosaic with 48 individually
tumbling cells. It is not an infinite spiral port or a Shadertoy runtime.

- Motion: manual assembly (1 = settled, 0 = dispersed), time loop, or
  beat phase with manual fallback when confidence is absent. Speed zero
  also uses the manual value. Scatter, tumble, stagger and optional
  audio envelope lift are independent. Impact and settle is an opt-in
  deterministic landing curve with adjustable damped hops; no simulation
  history, so manual scrubbing and reverse motion remain reproducible.
- Camera: orthographic zoom (default) or perspective orbit with distance, yaw
  and pitch; geometry: gap, half-thickness and bevel
  normal shading. Bevel changes normals, not the actual intersection
  geometry.
- Materials: ceramic, live-source texture, copper and obsidian (artistic
  classic lighting by default). Optional direct Cook–Torrance GGX lighting
  exposes roughness and metalness. Light azimuth, backdrop cast shadows,
  independent inter-shard shadows, five-tap soft directional shadows,
  four-direction local ambient occlusion,
  background source and effect mix are editable. GGX uses an artistic SDR
  ambient term; no environment map, color-managed HDR or full PBR pipeline.
- Quality: 1 or 4 samples; primary/shadow acceleration can be disabled
  as a reference. Both render paths use the same intersections.
- Mix zero returns the source; fully transparent pixels remain unchanged;
  source alpha is preserved. No new opaque coverage beyond the input.

## Quick start

Add a hypershader filter to a visible image/video source. Select
Voronoi Assembly. Start in Manual motion with Assembly at 1, then
reduce it toward 0 to scatter and tumble the cells. Select Live source
to retain imagery on the moving tiles. Try increasing Background source
to reveal cast shadows, and change Light azimuth to move them. Use
four-sample AA for smoother edges; it performs four analytical samples
per output pixel rather than promising a free quality increase.
For a tilted 3D view, select Perspective and adjust orbit yaw and pitch.
Enable Inter-shard shadow to occlude direct light between prisms, and
Local ambient occlusion to darken nearby surfaces. GGX lighting adds
roughness and metalness; the classic mode and zero shadow/AO strengths
retain the earlier appearance. Light angular spread at zero gives the
original hard-shadow path; increase it for fractional visibility using
five fixed light directions. Impact and settle reaches its landing position
earlier, then adds two damped hops; Landing bounce controls their height.

For automatic motion select Time loop and adjust Cycle speed. Beat loop
uses the existing audio clock when confidence is available; choose an
audio source and configure its analysis in the host controls. Audio lift
is optional and defaults to zero. When the beat clock is absent or the
time speed is zero, the Assembly slider still controls the pose.

## Implementation

The independent Python generator constructs a deterministic staggered
radial site set, plus a center and outer guard ring, and clips each
rendered cell against all site bisectors. It validates every vertex
against the original nearest-site inequalities, every local half-plane,
and storage capacity. It emits a balanced lookup tree into the native
effect. All generated geometry is original and finite; the private
Vor∞noi experiment is not imported.

The named passes use:
- 12x48 RGBA32F local geometry, baked once per history slot.
- 5x48 RGBA32F pose (bound, three basis vectors, geometry/material metadata).
- Two 1/8-resolution RGBA32F masks, each carrying four exact 12-bit
  masks for 48 cells. The primary sphere/rectangle overlap is conservative;
  the shadow sphere projected onto the backdrop has radius r/Lz.
  In perspective mode, four sphere-expanded camera frustum side planes
  conservatively test both the primary bounds and projected shadow bounds.
  For soft shadows the projected bound encloses all five directional
  projections, so no valid caster is lost.
- 48x2 RGBA32F surface-receiver masks: one row for direct light, one for
  local AO. Each caster sphere expands by the receiver sphere radius
  plus origin bias. The direct mask covers the complete light sample set;
  the AO mask encloses every possible ray of the finite AO length.
- Draw intersects local convex prisms analytically and shades the nearest
  hit. Backdrop shadows use the separate projected mask; inter-shard
  shadows and local AO use receiver masks plus per-ray sphere rejection
  and self exclusion. AO takes four deterministic hemisphere rays of
  length 0.28 world units. All new controls are opt-in. The soft-shadow
  estimate averages five binary visibility tests; it is not a continuous
  area-light integrator. Landing uses a disk-radius support bound to
  prevent tilted prisms penetrating the backdrop, not collision dynamics.

Logical persistent pass payload is 2*16*(12*48 + 5*48 + 48*2 +
2*ceil(width/8)*ceil(height/8)) bytes, excluding ordinary input/output
surfaces and driver overhead. The pose is evaluated every frame, the
immutable geometry is reused.

## Reproduction

    python3 scripts/generate-voronoi-assembly.py --check
    bash scripts/verify-voronoi-assembly.sh /path/to/hypershader.so
    HS_ASSEMBLY_HARDWARE=1 bash scripts/verify-voronoi-assembly.sh /path/to/hypershader.so

The focused probe loads the real module, checks manual determinism,
binned/unbinned byte parity at different phases and light angles (including
4x antialiasing), responsive gap/thickness/zoom/material/shadow controls,
six perspective orbit/phase/light combinations, inter-shard shadow,
GGX roughness/metalness and local AO response, fractional soft shadows,
soft shadow and AO receiver-mask parity, deterministic landing hops,
exact final settled pose and zero-softness restoration,
missing musical clock fallback, time animation, exact dry and transparent
input, mixed premultiplied SDR alpha parity, and baked/live pass counts.
Optional `HS_ASSEMBLY_PREVIEW` points to an existing directory for native
PPM captures. Hardware mode uses the existing local display and an isolated
OBS profile; the default runner uses Xvfb and Mesa software rendering.
Both passed on Linux, including NVIDIA RTX 2070 SUPER OpenGL 3.3
(driver 620.73.04). This is a correctness test, not a timing benchmark.

## Offline GPU measurements

The optional benchmark uses the actual native libobs OpenGL filter draw,
including capture and all live graph passes. It warms each setting,
alternates acceleration on/off, requires exact RGBA parity, and records
eight GPU timestamp samples per setting. It is an isolated deterministic
fixture at assembly 0.55, not a live OBS streaming FPS measurement.

    bash scripts/benchmark-voronoi-assembly.sh /path/to/hypershader.so 1280 720
    bash scripts/benchmark-voronoi-assembly.sh /path/to/hypershader.so 1920 1080

NVIDIA RTX 2070 SUPER, driver 620.73.04, December 5, 2026:

| Resolution | Profile | Unaccelerated median ms | Accelerated median ms | Speedup |
|---|---|---:|---:|---:|
| 1280x720 | Classic, hard backdrop shadow | 1.7186 | 0.4424 | 3.885x |
| 1280x720 | Perspective, GGX, soft shadows, inter-shard shadows, AO | 6.5233 | 2.5096 | 2.599x |
| 1280x720 | Advanced + four-sample AA | 28.0288 | 10.8905 | 2.574x |
| 1920x1080 | Classic, hard backdrop shadow | 5.6103 | 1.3353 | 4.201x |
| 1920x1080 | Advanced, single sample | 13.4085 | 4.5485 | 2.948x |
| 1920x1080 | Advanced + four-sample AA | 57.3772 | 21.2049 | 2.706x |

All six comparisons returned byte-identical pixels. The toggle compares
the complete acceleration system, not the incremental receiver mask
alone. These are small-sample, single-device measurements with no
guarantee for other scenes, resolutions, GPUs or concurrent workloads.
Full-quality 1080p AA exceeds a 16.67 ms 60 Hz frame budget even before
other OBS work; use single-sample mode for tighter budgets. Timer
retrieval is offline only and never added to the production render path.

Remaining: infinite streaming topology, continuous area lights, image-based
lighting, true collision simulation, real PCM/beat qualification, HDR and broader alpha/color-space qualification,
other graphics backends and representative live-scene performance. The native filter has a separate stateless A/B panel transition in
[VFX Lab](VFX-LAB.md), sharing the original geometry generator. It does
not share the filter's full prism renderer, lighting or acceleration.
Sight integration remains open.
