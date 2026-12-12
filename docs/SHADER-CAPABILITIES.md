# Native shader capability roadmap

Goal: provide functional equivalents of common game-engine shader
authoring primitives (Godot, Unreal and related environments) without
embedding those engines or silently substituting incompatible inputs.
External importers are adapters to the native runtime, not dependencies
of first-party effects. This is a capability roadmap, not a claim of
engine parity.

## Qualified first slice: portable sampling

Native `data/stdlib/sampling.glsl` is opt-in. It provides GLSL floor
remainder and texel-center, point clamp, point repeat, linear repeat and
linear mirror addressing with explicit texture dimensions. The repeat
seam uses four manually wrapped texel taps. This is deliberately
independent of hardware sampler-state switching on the same texture:
the native OBS/OpenGL probe reproduced sampler aliasing, and overloaded
helper functions also failed to resolve reliably.

Run:

    STDLIB_TEST_MODES=sampling bash scripts/verify-stdlib-loader.sh /path/to/hypershader.so

The test loads a real hypershader filter, renders a moving color fixture
with distinct left/right edge values, and compares all RGBA pixels for
27 frames. It exercises negative modulo, wrapping, clamping, mirror
addressing, texel centers and interpolation across the repeat seam.
Verified on Linux libobs/OpenGL; Windows/macOS, explicit mip levels and
mipmapped resource sampling are not yet qualified. No change to existing
native effects or the old translation of mod; use hsFloorMod explicitly.

## Qualified second slice: independent native render targets

The existing two-buffer filter graph supports immutable shader-declared
divisors (1, 2, 4, 8) and explicit RGBA16F intermediate data formats.
The full input remains available to each pass; current-pass, per-buffer
and output resolutions have separate built-in uniforms. Histories are
initialized at the actual sizes and reset on resize or shader replacement.
Existing effects that omit declarations use the original full-size/source
format defaults. Invalid allocation descriptors bypass the effect.

Linux libobs/OpenGL tests qualified default and half/quarter graphs,
signed and above-one history values, last-texel addressing, per-instance
isolation, user controls and compositing, odd-dimension resizing and invalid descriptors.
See [the graph contract](TWO-BUFFER-GRAPH.md). HDR input/output behavior,
other platforms, dynamic scaling, and end-to-end performance are not
yet qualified. Named ordered passes now extend the same scheduler.

## Qualified third slice: resource admission

The native graph has a default 512 MiB logical color-target payload cap
per instance, with a shader-declared lower limit. It counts the capture,
persistent buffers and conservative compositor reserve using overflow-safe
arithmetic. Oversized graphs release their render targets and bypass
until the source fits again; recovery starts with clean history.
Verified in the real Linux graph with repeated reject/recover cycles.
This is not an aggregate GPU memory manager or driver allocation estimate.

## Qualified fourth slice: external texture binding across passes

Existing four channel resources, their true dimensions and their shader
clock are rebound for every graph stage. Missing resources have an
opaque-black fallback and zero logical dimensions. A real image channel
pixel test failed before the fix and now passes for present, removed
and restored states. This does not yet expand the number of texture
slots or implement arbitrary named bindings. See [the graph contract](TWO-BUFFER-GRAPH.md).

## Qualified fifth slice: live OBS source textures

Existing channel slots can capture already-showing independent OBS
sources and scenes using the native renderer, in the filter graph
and standalone source. Weak references, source-removal checks,
self/parent/containing-scene rejection and reentry guards prevent the
tested stale-resource and recursive-render paths. Each slot is capped
at 128 MiB logical color payload. This is separate from the graph
budget. Tests cover image pixels, true capture sizes, hide/show, source
identity changes and removal. Hidden-source activation, transition
capture, arbitrary cross-shader cycles and HDR/platform parity are
not qualified.

## Qualified sixth slice: named texture bindings

Native `@input N` texture declarations map author-defined uniform names
and optional labels onto the four existing resource slots. Optional
`_resolution` and `_time` companions expose read-only runtime data.
The Linux graph test verifies two independent named image inputs,
actual dimensions/timing, labels, clearing/restoring, rejected duplicate
assignments and switching back to numbered inputs. A named standalone
source also passes the existing live capture lifecycle checks.
See [native shader vocabulary](NATIVE-SHADER-API.md#named-texture-inputs).
An expanded slot pool and name-keyed saved settings remain future work.

## Sight relative-depth reflection qualification

The single-pass relighting and separate temporal reflection graph
reuse existing Sight signals. Both use bounded screen-space height-field
tracing, optional resolution-aware sample caps, conservative ray
termination and coarse-budget Full-lattice recovery. The temporal
graph adds linked motion and a known-content-contradiction veto;
it does not reconstruct world-space geometry, off-screen radiance
or exact frame-aligned reprojection. Native Linux Mesa and NVIDIA
OpenGL pixel tests plus actual CUDA Depth Anything V2 integration
have passed, with the contact-shadow fixture variability documented.
Offline GPU timestamps are available for one hits technique, not
a live frame-time controller. Conservative hierarchical depth skipping
was tested but remains research-only because it was slower in the
measured software-renderer cases.
See [Sight relighting](sight-relighting.md).

## Qualified seventh slice: ordered persistent pass schedules

One to eight shader-named passes run through the existing graph
renderer and per-instance admission budget. Compiled uniform defaults
define explicit order, dimensions and formats. Each stage sees the
latest completed texture plus an explicit previous-frame texture.
The three-stage native fixture checks signed and above-one histories,
resource dimensions, same-frame dependencies, forward history reads,
controls, compositing, isolation and resize. Malformed plans reject
before replacement. This is a bounded ordered scheduler, not an
automatic dependency sorter or automatic lifetime inference. Explicit
transient lifetime descriptors and compatible target reuse are available
for named filter graphs. Explicit
immutable UV/resolution-only named pass baking is available in SDR, with
GPU-resident ping-pong reuse and normal live final composition.

## Qualified eighth slice: fixed data tables and convex geometry

Named filter passes support immutable fixed extents and RGBA32F storage,
with exact full-float budget accounting and existing reset semantics.
The Linux native regression exercises a 37×160 baked table, signed
fractional data and exact 65535 values, reload/resize and invalid descriptors.
Legacy A/B and named transition format contracts remain unchanged.

[Voronoi Assembly](voronoi-assembly.md) uses a 12×48 baked geometry table,
5×48 live pose table and separate 1/8-resolution primary/shadow masks.
It renders finite convex prisms using local-space ray intersections,
with orthographic or perspective orbit, optional inter-shard shadows,
bounded local AO and direct GGX lighting. A fixed 48x2 receiver mask
accelerates surface visibility, and a five-direction shadow estimate
uses conservative bounds for the complete sample set. An optional
64x160 live environment table provides cosine diffuse and approximate
GGX roughness bands from procedural studio lighting or a panorama.
A second baked 48-cell bank supplies a repeating streamed topology;
periodic nearest-image queries allow a view to span multiple periods
without increasing the live pose count. Streaming is orthographic.
The native binned and unbinned paths are byte-identical in tested phases,
light angles and antialiasing modes. This is analytical fullscreen
geometry, not a general mesh pipeline, and not a frame-time benchmark.

## Capability matrix

| Primitive | Current boundary | Next |
| --- | --- | --- |
| Scalar/vector math, timing, UV, controls | Existing; portable sampling qualified | Audit actual library functions and portable intrinsics, verify numerical parity |
| Texture inputs | Four named or numbered input slots, source image, auxiliary signals; image and showing-source capture verified | Expand resource pool, type/size/format/color-space declarations |
| Sampling | Native linear clamp plus opt-in addressing helpers | Mipmap and explicit LOD qualification, per-resource sampler capability probes |
| Texture storage | Native 2D inputs and selected float data textures | Cubemap, volume, arrays/atlas, linear data formats and limits |
| Render passes | One to eight named ordered persistent passes or existing A/B, Draw; independent size, fixed named-filter extents and RGBA16F/RGBA32F; explicit SDR transition lane | Explicit dependency DAG, transient resources, source lane and aggregate admission |
| Temporal state | Previous output and two persistent buffers with sized initial histories and resize reset | Named history, lifetime and aggregate memory budgets |
| Scene buffers | Sight depth, flow, matte and tracking; estimated, not engine G-buffer | Unified sampling contract with valid/fresh/provenance and camera-space metadata |
| Geometry | Fullscreen draw, shader-side helpers and finite analytical convex prisms | Subdivided planes, mesh vertex attributes, transforms, depth and instance drawing |
| Materials | Lighting/material helper files, not a general pipeline | Common surface record, light evaluation, normal/tangent conventions |
| Simulation | Fragment feedback; particle helper files | Bounded float state passes, particles and spatial effects |
| Compute | No general compute dispatch | Evaluate only after native raster/feedback limits are established |

## Implementation order

1. Resource contracts and native pixel tests. Prefer existing libobs
   facilities where actual backend behavior permits it. Keep shader
   authoring controls, texture declarations and builder capability
   descriptions aligned.
2. Independent pass dimensions/formats, resource-resolution uniforms
   and resize tests are implemented for the two-buffer filter.
   Per-instance logical graph allocation budget is implemented.
   Named ordered schedules use the same renderer and admission budget.
   Automatic dependency scheduling, transient resource reuse and
   aggregate GPU admission remain planned.
3. Expose scene inputs through one provider-independent API. Never label
   monocular estimated depth, optical flow or derived normals as genuine
   game-engine geometry. Missing/stale inputs must be explicit.
4. Add geometry, material and simulation primitives incrementally with
   actual isolated native render tests. Consider compute only for
   workloads that cannot be served by native render passes.

Do not claim platform parity based on a header, generated shader or
successful compilation alone. Require rendered fixtures, resize/reload
and teardown checks where applicable, and a capability report for each
supported graphics backend. Existing shader IDs and settings remain
stable. All new distributable runtime assets need explicit provenance
and inventory entries.

## Native HDR scope metadata

The optional float4 `hs_color_info` is read-only and supplied only in the
ordinary matching-space single-pass filter path: x=1 SDR, 2 extended
Rec.709, 3 scRGB, or 0 unavailable; y=OBS SDR white in nits, z=nominal
HDR peak, w=linear sampler flag. No guarantee for high-precision SDR,
graph/feedback/compositor, source or transition lanes. In unavailable
contexts the HDR Scope shader passes input through. It deliberately
inspects opaque samples only; it does not guess alpha association.
False-color palette uses the declared space and white; negative RGB,
reference-white exceedance and nominal-peak warnings are independent.
Reference tests exercise SDR and actual FP16 scRGB on Mesa and NVIDIA.
No HDR display/encoder or whole-scene histogram claim.

### Color-domain-safe feedback capture

The filter feedback path now creates its input and two history surfaces in
the negotiated upstream color space. Same-resolution color changes (including
changes between spaces sharing RGBA16F) invalidate the entire feedback epoch
and seed history from the current input. The GPU-only input capture helper is
shared by the feedback, graph and compositor filter paths; nested filters
and custom-draw sources own their effect loops, while ordinary sources use
the default Draw effect. Graph and compositor color-domain policies are
unchanged. No public texture lease, cross-plugin dependency or new HDR
metadata promise.

Run `scripts/verify-feedback-color.sh MODULE DATA` for the isolated libobs
regression; `HS_SCOPE_HARDWARE=1` selects the current display for hardware GL.
The synthetic custom-draw fixture checks five same-size transitions among
SDR, FP16 SDR, extended 709 and scRGB, and changes an input pixel in each
domain to verify that ordinary history still persists. Red/blue/alpha are
compared against a direct matching-domain reference; green is intentionally
modified to verify the filter is active. Mesa differs by one FP16 ULP on
one column, NVIDIA RTX 2070 SUPER matches the tested components exactly.
This does not qualify arbitrary shader color math, HDR compositing, real HDR
media, output encoding, transparency blending or performance.


### Feedback coefficient timing and associated-alpha boundaries

Ink Currents, Liquid Light, Vidicon Afterglow, Ink Reaction / Two-Buffer
and Ripple Glass caustic memory calibrate retention to the original
60 Hz preset coefficients using the speed-scaled `hs_delta_time`.
A zero time step retains the coefficient state; elapsed time per step
is capped at 250 ms. Ink Currents also scales additive pigment injection
by the geometric sum and both advection effects scale their displacement.
The ripple wave PDE and reaction-diffusion solver remain per-render steps:
this is a retention correction, not frame-rate-independent simulation.
RGBA8 quantization, multiple renders in a tick, HDR graph color and
variable-FPS whole-effect equivalence are not qualified by this change.

These five effects plus Optical Halation convert captured associated RGB
to straight RGB for their final Draw output. Dry settings preserve
the captured source color and alpha; wet settings retain its silhouette.
Optical Halation does not extend coverage outside the source alpha.
Opaque 60 Hz coefficient semantics remain unchanged. Existing wet SDR
saturation is not an HDR grading guarantee.

Verification: `scripts/verify-feedback-timing.sh` renders six real
shader-pass recurrences on float ping-pong surfaces for one second at
30/60/120 steps, including zero delta, zero retention and a stalled step.
`scripts/verify-feedback-alpha.sh <module> [data]` exercises seven real
native OBS filter paths on four alpha bands. It checks actual dry parity,
wet response, unchanged alpha and premultiplied SDR output bounds.

#### Opt-in associated filter history

Afterimage Press formerly multiplied partial alpha twice after the
upstream capture. A history filter can now declare the read-only float
`hs_history_associated` alongside `hs_history`. The native non-graph,
non-MediaPipe filter-history lane sets it to 1: both image and previous
history are associated RGBA, and Draw must return associated RGBA.
History is written with blending disabled, seeded from the current
captured input, and drawn once with associated source-over blending.
The optional output compositor decodes both associated layers before
opacity and blend calculations; history itself remains independent of
output composition. The flag is 0 in other lanes. Effects without
this flag (including P-Frame Drift, Warp Tape and source feedback)
retain the legacy contract; this is not a blanket alpha migration.
Afterimage's artistic calculations use straight color and associate
the result once. Its wet feedback is a nonlinear per-render recurrence,
not a simple exponential decay; its temporal behavior is unchanged.

Actual native OBS mixed-alpha tests: all seven filters pass; Afterimage
base-only, effect-only, half-opacity and source-over composition pass,
including switching back to raw output. The associated-history synthetic
fixture and actual Afterimage shader pass SDR, high-precision SDR,
extended Rec.709 and scRGB changes on Mesa and NVIDIA, including
negative and above-white dry values and unchanged partial alpha.
FP16 interior tolerance is one ULP; Mesa's sharp boundary incurs up to
two ULP on one column (408 RGB components), NVIDIA no extra rounding.
SDR RGBA8 history allows one code value. Wet output is finite and
responsive, not HDR artistic equivalence or HDR compositor/display
qualification. Reproduce with `HS_FEEDBACK_ASSOCIATED=1 scripts/verify-feedback-color.sh MODULE DATA`
(and `HS_SCOPE_HARDWARE=1` for native hardware). Legacy feedback-color,
P-Frame runtime, source feedback and all seven global composition cases
also pass. No universal frame-rate-independent simulation claim.
