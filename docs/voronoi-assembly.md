# Voronoi Assembly

Select **Voronoi Assembly** in the native hypershader filter catalog.
The first-party effect offers a finite radial 3D mosaic with 48 individually
tumbling cells and an independently generated repeating streaming mosaic.
It is not a port of the original infinite spiral or a Shadertoy runtime.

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
  ambient term; optional studio or panorama environment lighting adds
  diffuse and roughness-dependent specular contributions. No color-managed
  HDR or full PBR pipeline.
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

## Streaming mosaic

Under Geometry, switch **Topology** to **Streaming mosaic**. The original
radial assembly remains the default. The streaming world is a seamless
periodic Voronoi tessellation: 48 jittered sites in an 8-by-6 lattice,
repeated over a 6.4-by-4.8 world-unit period. Travel X/Y are normalized
period offsets; 0 and 1 represent the same position. Automatic travel
uses independent signed horizontal and vertical speeds in periods/sec,
added to the manual offset. Turn it off to scrub a deterministic position.

Zoom operates over the repeated world, including views wider than one
period. Ceramic/copper/obsidian repeat with the cell geometry; Live
source maps one source image across each period. The geometry animation
uses the existing manual/time/beat assembly controls, with smaller
bounded tilt (up to 0.18 radians), lift, thickness and optional landing
hops to keep periodic visibility queries valid. Scatter controls lift
rather than radial separation in this mode. Streaming is orthographic;
the saved perspective controls apply only when returning to radial
assembly. Environment lighting, backdrop/inter-shard shadows, soft
shadows, AO and the existing AA option continue to work.

This is infinite *repetition* of a fixed periodic topology, not infinite
unique cells or the reference shader's spiral. The phase is reduced to
one period in shader arithmetic; very long host-clock sessions may lose
subpixel precision. No per-travel allocation, CPU upload or history grows.

## Environment lighting

Under Environment, select Studio lights for a built-in warm key, cool
fill and rim, or Panorama (Input 0) and load a 2:1 equirectangular
image in the first host texture slot. Longitude wraps; rotation is
about the geometry's Z axis. Use GGX lighting to control reflection
roughness and metallic response. Environment strength, diffuse and
reflection contribution are independent. Off, zero strength, both
contributions zero, or a missing panorama restore the previous
lighting exactly. Source alpha is unchanged. The panorama is lighting
data, not an opaque background or a projected scene reflection.

The new 64x160 RGBA32F live pass packs five 64x32 directional bands:
unfiltered radiance, three progressively rougher GGX estimates, and
one cosine-weighted diffuse estimate. The latter four use 24
deterministic samples each; runtime interpolates adjacent roughness
bands and keeps sampling within each band's half-texel inset.
The table is regenerated once per render for changing textures and
controls, and returns zero when disabled. It is not a frozen bake,
an HDR radiance pipeline, a BRDF LUT or a full split-sum integrator.
Input RGB is interpreted as SDR artistic radiance (alpha is ignored);
the final SDR output saturates. Additional local reflections and
physically calibrated color/energy remain outside this implementation.

## Implementation

The independent Python generator constructs a deterministic staggered
radial site set, plus a center and outer guard ring, and clips each
rendered cell against all site bisectors. It validates every vertex
against the original nearest-site inequalities, every local half-plane,
and storage capacity. It emits a balanced lookup tree into the native
effect. A second bank of 48 periodic cells clips each site against the
complete adjacent translated site set. The generator checks nearest-site
inequalities, plane support, radius, total periodic area and the maximum
ray reach. All geometry is independently authored; the private
Vor∞noi experiment is not imported.

The named passes use:
- 12x96 RGBA32F local geometry (48 radial + 48 periodic records), baked
  once per history slot. Only 48 live rows are used at once.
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
- 64x160 RGBA32F live environment lighting table (five directional bands).
- Draw intersects local convex prisms analytically and shades the nearest
  hit. Backdrop shadows use the separate projected mask; inter-shard
  shadows and local AO use receiver masks plus per-ray sphere rejection
  and self exclusion. AO takes four deterministic hemisphere rays of
  length 0.28 world units. All new controls are opt-in. The soft-shadow
  estimate averages five binary visibility tests; it is not a continuous
  area-light integrator. Landing uses a disk-radius support bound to
  prevent tilted prisms penetrating the backdrop, not collision dynamics.

In streaming mode the primary and secondary rays choose the nearest
periodic image of each cell relative to the ray origin. The primary
and projected-shadow bin tests choose the nearest image relative to the
tile center; receiver AO masks use periodic distance, and direct-light
receiver masks use a conservative radial reach. The bounded geometry and
light slope guarantee an intersecting image cannot be farther than half
the shorter period on either axis. Thus even a view spanning multiple
periods does not require additional poses, masks or scene history.

Logical pass payload is 2*16*12*96 + 16*(5*48 + 48*2 + 64*160 +
2*ceil(width/8)*ceil(height/8)) bytes, excluding ordinary input/output
surfaces and driver overhead. The five live RGBA32F passes (pose,
primary/shadow bins, receivers and environment) are transient through
Draw; their lifetimes overlap, so they retain distinct physical targets.
The baked geometry keeps both persistent slots. This reduces 12 pass
targets to seven and saves 1,206,016 bytes of logical payload at
1920x1080, not measured driver VRAM. The pose is evaluated every frame,
the immutable geometry is reused.

## Reproduction

    python3 scripts/generate-voronoi-assembly.py --check
    bash scripts/verify-voronoi-assembly.sh /path/to/hypershader.so
    HS_ASSEMBLY_HARDWARE=1 bash scripts/verify-voronoi-assembly.sh /path/to/hypershader.so
    HS_ASSEMBLY_HARDWARE=1 bash scripts/verify-voronoi-transient.sh /path/to/hypershader.so

The transient comparison generates a persistent reference from the
shipped effect, runs the full native probe on each and compares all
RGBA bytes across 33 deterministic states. Wall-clock motion is
behavior-tested rather than included in the exact comparison.

The focused probe loads the real module, checks manual determinism,
binned/unbinned byte parity at different phases and light angles (including
4x antialiasing), responsive gap/thickness/zoom/material/shadow controls,
six perspective orbit/phase/light combinations, inter-shard shadow,
GGX roughness/metalness and local AO response, fractional soft shadows,
soft shadow and AO receiver-mask parity, deterministic landing hops,
exact final settled pose and zero-softness restoration,
periodic travel and zoom, automatic signed travel, full-period spatial
parity in two axes, acceleration parity at extreme motion/shadow settings,
and exact return to radial assembly,
missing musical clock fallback, time animation, exact dry and transparent
input, mixed premultiplied SDR alpha parity, and baked/live pass counts.
The environment probe uses two generated panoramic bitmap inputs, checks
image swaps/removal, independent diffuse/specular controls, rotation,
roughness/metalness response, alpha, determinism and exact disabled fallback.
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

All six comparisons above returned byte-identical pixels. These are
the pre-environment checkpoint measurements. A subsequent 1080p run
with the additional environment pass measured:

| Profile | Unaccelerated median ms | Accelerated median ms | Speedup |
|---|---:|---:|---:|
| Classic | 3.1941 | 0.7842 | 4.073x |
| Advanced | 13.3007 | 4.5332 | 2.934x |
| Advanced + four-sample AA | 57.2226 | 21.2614 | 2.691x |
| Advanced + procedural studio environment | 13.4211 | 4.6076 | 2.913x |

All four additional comparisons had exact pixel parity. The small
single-run difference between advanced and studio environment medians
is not an isolated pass measurement or a guaranteed incremental cost.
Panorama timing remains unmeasured.

The periodic-topology checkpoint adds a fifth benchmark profile:
streaming mosaic at zoom 0.4, advanced GGX/soft-shadow/AO lighting,
single sample, no environment. At 1920x1080 on the same RTX 2070
SUPER it measured 22.8083 ms unaccelerated and 13.5250 ms accelerated
(1.686x), with byte-identical output. This wide view spans more than
one period, so it fills substantially more of the frame with geometry
than the finite radial profile. It is an isolated GPU-draw measurement,
not a 60 FPS guarantee. The other four profiles also passed exact
parity in that run (classic 4.2538 -> 2.4638 ms, advanced 14.7251 ->
4.8080 ms, advanced 4AA 65.3549 -> 24.0241 ms, advanced studio
14.8876 -> 4.9059 ms). These separate-session medians are not a controlled
before/after measurement of the cost of adding periodic support.

The native periodicity fixture compares constant-background ceramic
renders at two screen positions separated by a complete world period.
On both Mesa and NVIDIA, 6528 horizontal and 960 vertical pixel pairs
matched within one 8-bit code value, with no outliers. The accelerated
and unaccelerated output at each position was byte-identical.
 The toggle compares
the complete acceleration system, not the incremental receiver mask
alone. These are small-sample, single-device measurements with no
guarantee for other scenes, resolutions, GPUs or concurrent workloads.
Full-quality 1080p AA exceeds a 16.67 ms 60 Hz frame budget even before
other OBS work; use single-sample mode for tighter budgets. Timer
retrieval is offline only and never added to the production render path.

Remaining: non-repeating streamed topology, perspective streaming,
continuous area lights, calibrated HDR
environment lighting, true collision simulation, real PCM/beat qualification, HDR and broader alpha/color-space qualification,
other graphics backends and representative live-scene performance. The native filter has a separate stateless A/B panel transition in
[VFX Lab](VFX-LAB.md), sharing the original geometry generator. It does
not share the filter's full prism renderer, lighting or acceleration.
Sight integration remains open.

### December 13 shader-switch crash investigation

The reported OBS 32.2.0 session on RTX 2070 SUPER ended immediately
after successful compilation of Voronoi Assembly following Tessera
Tracking Ink. No matching OBS core or fatal driver record was found.
The exact failure has not been reproduced in isolation.

Inspection found a separate unsafe ownership pattern: asynchronous
shader completion and settings update both freed and replaced the same
requested shader-path string, and picker callbacks read that pointer
without synchronization. The request now owns its path, publishes it
under the instance mutex and graphics context before queuing the job,
and assigns a request generation. Superseded completion jobs are
discarded before compilation. Completion no longer writes the requested
path; UI path consumers copy it under the mutex. The picker relies on
the compiler's deferred property refresh rather than comparing mutable
paths. These changes remove a concrete lifetime hazard; they are not a
verified root-cause diagnosis of the reported OBS exit.

The native switch regression exercises six selections through the
actual preset modified callback, checks compile receipts, renders
and rebuilds properties. The 1280x720 camera-like source was tested
on the RTX 2070 SUPER with the installed Emulens and Sight Unified
Tracking filters and a copied local face-landmarker task in an
isolated profile. All six switches passed, and the face tracker loaded.
A simpler standalone switch fixture also passed with the old module,
so a green switch test is not proof that the original crash is fixed.
The native Voronoi Assembly suite passed after its animation assertion
was changed to inspect several sampled phases rather than a single
potentially symmetric pair. This reduces timing sensitivity; it is
not a proof of phase-independent sampling.

    HS_ASSEMBLY_HARDWARE=1 bash scripts/verify-voronoi-switch.sh MODULE DATA
    HS_ASSEMBLY_HARDWARE=1 HS_SWITCH_FACE_MODEL=/path/to/face_landmarker.task bash scripts/verify-voronoi-switch.sh MODULE DATA SIGHT_MODULE SIGHT_DATA EMULENS_MODULE EMULENS_DATA

The fixture is synthetic video, not the user's camera or complete
frontend/scene; actual live-scene qualification remains outstanding.
The legacy shader-UI-boundaries and category-picker suites also failed
against the pre-patch installed build (missing shader/catalog fixtures
and UI handler errors); they are not reported as passing.

The ownership correction was committed as 0862173. The staged candidate
passed the six-selection native switch fixture with the installed
Emulens and Sight Unified Tracking modules and a copied local face
model. The installed module was verified byte-identical to that candidate.

The regression exercises real preset callbacks, compilation receipts,
rendering, properties reconstruction and teardown using synthetic
1280x720 video. It does not reproduce the complete original OBS scene.

The stale-job generation guard is implemented, but a deterministic
regression forcing an obsolete completion after a newer request remains
outstanding. Do not treat sequential successful switches as coverage
of every asynchronous ordering.

Incident status: a concrete ownership hazard was corrected and native
qualification passed. The reported crash's exact cause and elimination
remain unverified.
