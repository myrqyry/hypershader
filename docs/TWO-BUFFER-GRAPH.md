# Persistent render graphs — native OBS effect runtime

## Available now
Opt-in fixed three-stage sequence, executed by the production hypershader filter:
1. Capture the unfiltered upstream image.
2. Run technique BufferA, with its own two ping-pong history targets.
3. Run technique BufferB, sampling the **current** BufferA and its own previous-frame state.
4. Run technique Draw, sampling both **current** A and B.
5. Swap both history targets only after successful rendering.

Existing one-pass effects keep their existing Draw and hs_history paths.
BufferA and BufferB support independent bounded resolutions and optional
RGBA16F storage. Their existing contract is implemented by the same
scheduler as the named pass form below.

## Named ordered passes

For a text-first alternative to writing the descriptors by hand, see
[Declarative native pipeline authoring](PIPELINE-AUTHORING.md).
The compiler emits the same named-pass contract; it adds no runtime.


For new effects, declare one to eight named persistent passes. The order
uniform is immutable metadata, not a slider. For example, the following
is one pass declaration (a complete effect also needs its vertex/pixel
functions, a matching Pass_integrate technique and final Draw technique):

```hlsl
uniform int hs_pass_integrate_order = 0;
uniform int hs_pass_integrate_divisor = 2;
uniform int hs_pass_integrate_format = 1;
uniform texture2d hs_pass_integrate;
uniform texture2d hs_pass_integrate_previous;
uniform float3 hs_pass_integrate_resolution;
```

Use lowercase identifiers starting with a letter (up to 24 characters,
letters, digits and underscores). Resource companion suffixes
`_order`, `_previous`, `_resolution`, `_divisor`, `_format`, `_bake`, `_width`, `_height`, `_transient`, `_last_use` are
reserved at the end of pass identifiers. Orders must be unique and
contiguous from zero, regardless of declaration or technique order.
For each id, declare a matching `Pass_<id>` technique and a current
texture2d binding, plus a previous binding for persistent stages, and
optionally the float3 resolution binding. Use divisor 1,
2, 4 or 8 and format 0 (source format) or 1 (RGBA16F), as for A/B.
The final Draw technique renders at full source resolution.

Named **filter** passes additionally support `_format = 2` (RGBA32F)
and paired immutable `_width` / `_height` descriptors for compact data
textures independent of the source dimensions. Both dimensions must be
positive integers at most 8192; fixed dimensions cannot be combined
with a divisor other than 1. Omit both to retain relative sizing.
For example:

```hlsl
uniform int hs_pass_geometry_order = 0;
uniform int hs_pass_geometry_width = 37;
uniform int hs_pass_geometry_height = 160;
uniform int hs_pass_geometry_format = 2;
uniform int hs_pass_geometry_bake = 1;
uniform texture2d hs_pass_geometry;
uniform texture2d hs_pass_geometry_previous;
uniform float3 hs_pass_geometry_resolution;
```

Use point sampling at texel centers for numeric records. The pass's
`hs_resolution` and named resolution report its actual dimensions;
`hs_graph_output_resolution` remains the full source size. The ordinary
budget preflight counts two surfaces at 16 bytes/texel for RGBA32F.
Fixed descriptors and format 2 are not enabled for legacy A/B or
transition graphs. Existing graph reset/reload/resize semantics remain:
even a fixed baked resource is invalidated when the graph resets.
No silent precision downgrade occurs.

Qualification: `HS_BAKE_FIXED=1 bash scripts/verify-baked-graph.sh MODULE`
checks actual libobs fixed-size rendering, precision beyond half-float,
previous/current parity, baked cache hits, reload and resize.


Before each pass, the unsuffixed resource represents the most recently
completed result: current-frame output for earlier stages, previous
frame for the current or later stages. The explicit `_previous`
resource always refers to the previous successful graph frame.
In Draw all unsuffixed resources refer to current-frame results.
The full-sized original image, controls, external texture inputs and
resolution/time built-ins are rebound through the existing renderer.
This is an ordered schedule with implicit texture sampling dependencies,
not an automatically sorted DAG or shader-language dependency analysis.
Persistent stages own two history surfaces. Use explicit
`_previous` for intentional temporal dependencies. Named filter passes can explicitly opt into current-frame-only transient storage below.

The loader rejects noncontiguous or duplicate orders, out-of-range
orders, unknown reserved resource names, missing techniques, incorrect
resource types and invalid allocation descriptors. A rejected named
schedule leaves the previous working effect in place. Do not mix the
named form with BufferA/BufferB. Named schedules default to filters; explicitly opted-in SDR A/B transitions are described in [TRANSITION-GRAPHS.md](TRANSITION-GRAPHS.md).
The existing A/B contract remains supported, not a second renderer.

The native fixture
[`ordered_pass_graph.effect`](../data/shaders/tests/ordered_pass_graph.effect)
contains a complete integrate/diffuse/resolve schedule. The regression
runner also derives an eight-pass chain and six malformed schedules
inside an isolated copy of the plugin data directory.

## Transient passes and physical target reuse

For a purely current-frame intermediate in a named filter graph:

```hlsl
uniform int hs_pass_blur_order = 1;
uniform int hs_pass_blur_divisor = 2;
uniform int hs_pass_blur_transient = 1;
uniform int hs_pass_blur_last_use = 2;
uniform texture2d hs_pass_blur;
```

Transient values are 0 (default persistent) or 1. Omit the previous
texture for a transient pass. Last use is the final consumer's order,
inclusive; Draw is numbered N for an N-pass graph. Omit last-use to
retain the result through Draw. Valid values run from the producer's
order through N. Persistent passes cannot declare last-use. Transient
passes cannot combine with baking or the transition lane. Invalid
descriptors retain the previous working effect.

The planner assigns one physical surface per transient owner and may
reuse it only after the owner's inclusive lifetime ends, with identical
divisor, fixed width/height and format descriptors. Persistent history
retains its own two surfaces. Unproduced or expired transient bindings
receive the existing opaque-black 1x1 fallback, never the active write
target; resolution uniforms describe the logical pass, so do not sample
an unavailable texture with integer coordinates. The lifetime is an
explicit shader-author assertion, not inferred dependency analysis.
The visual Builder still emits persistent graphs.

The existing logical reservation counts physical owners and the
conservative capture/compositor allowance; it is not driver VRAM.
A four-stage reference (one persistent, three transient) uses four
pass targets rather than eight. The native regression compares every
RGBA byte for aligned distinct output states, verifies reservation
counters and malformed descriptor rejection, and also exercises
fixed-size RGBA32F intermediates. The same running source is resized
through two odd extents and back to its original dimensions; each
resize checks reset history, target count, reservation and exact output
parity with the persistent reference for 20 frames.

```bash
bash scripts/verify-transient-graph.sh MODULE "$PWD/data" all
HS_TRANSIENT_HARDWARE=1 bash scripts/verify-transient-graph.sh MODULE "$PWD/data" all
```

The hardware option uses the current display; both runs use isolated
libobs hosts and temporary fixture shaders. No automatic conversion
of existing effects, frame-time improvement or measured VRAM claim.

The shipped **Detail Pixel Art** filter now explicitly opts both passes
into transient storage. Outline is consumed by Reduce; Reduce is consumed
by Draw. Neither samples history, and their different dimensions mean
they do not share an allocation. This removes one full-size and one
quarter-width/height color target. On SDR 1920x1080 the logical reduction
is 8,812,800 bytes (about 8.4 MiB); actual driver memory is not measured.

```bash
bash scripts/verify-pixel-art-transient.sh MODULE
HS_PROBE_CURRENT_DISPLAY=1 bash scripts/verify-pixel-art-transient.sh MODULE
```

The probe compares all RGBA bytes at two independently initialized
resolutions, including odd dimensions, for three pixel sizes, palette
quantization and bypass. Each running filter also receives new source
textures at 233x131 and 257x149 before returning to its initial extent.
The resize regression checks stable wet output, exact dry bypass,
reservation accounting and full-frame persistent/transient parity.

## Immutable procedural pass baking

Inspired by [QuickBaker](https://github.com/EmbarrassingMoment/QuickBaker),
named passes may explicitly declare:

```hlsl
uniform int hs_pass_field_bake = 1;
```

The declaration is an immutable author assertion, not a user slider or
automatic shader analysis. A baked technique must depend **only** on its
UV, graph/pass resolutions and fixed compile-time constants. Do not use
source/channel textures, other graph passes, previous textures, time,
frame count, audio, tracking, pointer or editable parameters. Put live
controls and animation in ordinary passes or final Draw instead. Missing
or zero descriptor means live execution; values other than 0/1 reject
the named plan. Existing legacy A/B passes do not opt in.

Both existing ping-pong slots are rendered once (preserving the initial
opaque-black history and previous-frame semantics). After both successful
frames, a static pass returns its retained GPU texture rather than
executing its technique again. Final Draw and unbaked passes still run on
every graph render. Shader replacement, history reset, resize, format or
unsupported rendering context invalidate bake slots. Only ordinary SDR
graph contexts are eligible; other contexts retain the original renderer.
No texture export, CPU readback, extra target, cross-instance sharing,
persistent disk asset or automatic dependency detection is introduced.
The existing two-surface graph admission budget is unchanged.

`hypershader_graph_bake_stats_v1(out int baked_draws, out int baked_hits,
out int live_draws)` reports lifetime pass evaluations/hits (not whole
frames or GPU timings). Each technique may have multiple draw calls.
The native fixture verifies byte-identical baked vs live reference,
advancing frame parity, reload and resize on Mesa and NVIDIA OpenGL.
The shipped **Etched Glass (Baked)** filter is a practical example:
fixed five-octave procedural texture, live refraction and moving highlight.


A fixed numerical grid does not imply immutable contents. A seed derived
from a replaceable external texture must remain live, even if its
dimensions never change.

For iterative solvers, a small persistent convergence texture can retain
a numerical status across frames. Shader branches may copy settled
values rather than repeat relaxation, but this does not skip host graph
dispatches.

See [harmonic reconstruction](diffusion-curves.md#solver-graph) for a verified
fixed-grid RGBA32F solver, mutable seed, transient tiled reduction and
persistent 1x1 status pass. Its measured optimization applies to that
specific graph rather than all named-pass effects.

## Contract
A graph effect must declare all four texture uniforms hs_buffer_a,
hs_buffer_b, hs_buffer_a_previous, hs_buffer_b_previous, and techniques BufferA,
BufferB, Draw. A normal effect with only Draw is unchanged.

In BufferA, hs_buffer_a and hs_buffer_b refer to prior-frame buffers.
In BufferB, hs_buffer_a is current frame A and hs_buffer_b is prior-frame B.
In Draw, hs_buffer_a and hs_buffer_b refer to current frame buffers.
In all stages, hs_buffer_a_previous and hs_buffer_b_previous refer to the prior frame.

On the first frame after a shader change or resize, prior textures are
initialized to opaque black at their actual configured sizes and formats, never uninitialized GPU contents or a one-pixel substitute. Optional int hs_graph_frame
starts at 0, resets on shader replacement or render-target resize,
and increases only after a successful graph frame. This is separate from OBS hs_frame_index.

The same original input image is bound into all three stages. Per-shader
metadata controls are rebound before each stage because effect parameters
can be reset by OBS technique loops. A real libobs test checks that
a saved output-gain control actually changes the final rendered pixels.

## Sight history and resource provenance

Graph history advances only after successful execution. For Sight
flow consumers, the artistic `hs_sight_flow_step` indicates a new
sequence after seeding; `hs_sight_flow_linked_step` additionally
requires an explicit predecessor matching the previously consumed
flow sequence. Neither guarantees that capture endpoints equal the
graph's render ticks. Missing linked evidence leaves the strict
gate closed. Reset and resize clear retained graph provenance.

Two source-local read-only procedures expose completed graph records:
`hypershader_graph_provenance_v1` reports actual bound resource
sequences, capture video-frame timestamps, render timestamps and
borrowed/private depth transport for current and previous graph
draws. `hypershader_graph_content_v1` reports input, depth, flow,
flow predecessor and prior input generation/revision pairs,
`depth_borrowed`, `depth_matches_input`, `motion_matches_inputs`
and `content_conflict`. Query with a live source reference under
the owning graphics context; check availability. Missing evidence
is zero. These are retained completed-draw records, not producer-head
state or a heartbeat. Resource presence does not prove every pixel
or branch sampled it.

Only a cooperating, certified opaque SDR source with a validated
analysis-only path qualifies for RGB-content correspondence.
A weak source reference ties prior content to the source lifetime.
Exact bound depth/flow sequences are checked against producer
identity; unknown or changed publications cannot certify an older
texture. The optional `hs_sight_content_conflict` uniform vetoes
history on known contradictions, without treating unknown ordinary
video as contradictory. A successful comparison does not bypass
the linked-motion or shader-specific confidence gates.

The shipped [Sight: Temporal Reflections](sight-relighting.md#optional-temporal-reflection-graph)
graph uses two full-resolution RGBA16F named passes. Each owns two
persistent textures (about 63.3 MiB at 1080p in total before capture
and compositor reserve). Its trace budget does not change allocation
descriptors. The native graph cannot infer exact content identity
or synchronize independent producers by itself. See the
[qualification and diagnostic details](sight-relighting.md#render-graph-provenance).

## Independent buffer size and precision

The following optional shader declarations are allocation descriptors, not
user controls. They are read once at shader load, before allocating graph
resources, and never from saved slider values.

```hlsl
uniform int hs_buffer_a_divisor = 2; // half width and height
uniform int hs_buffer_b_divisor = 4; // quarter width and height
uniform int hs_buffer_a_format = 1;  // RGBA16F signed/HDR data
uniform int hs_buffer_b_format = 1;
uniform float3 hs_resolution;
uniform float3 hs_buffer_a_resolution;
uniform float3 hs_buffer_b_resolution;
uniform float3 hs_graph_output_resolution;
```

Divisors must be 1, 2, 4 or 8. The default is 1; each dimension is
rounded up independently. Format 0 (default) follows the upstream
capture format; 1 explicitly uses RGBA16F. Invalid descriptor types,
missing initializers or values cause the graph to pass the upstream
source through with a logged diagnostic. The final Draw stage remains
full resolution and uses the source/output format. The original image
remains full resolution in every stage.

All resolution vectors contain width, height and aspect ratio. Within
BufferA/B, hs_resolution is that pass's actual target size; within Draw it
is the full output size. The other three resolution uniforms retain
their respective resource dimensions across all stages, including the
first initialized history. Use those sizes for integer texel fetches
and texel offsets rather than assuming the viewport and all textures
are equal. Shader replacement and source resize reset the history.

Example: on a 1920 x 1080 input, half-size BufferA and quarter-size
BufferB contain 648,000 pixels in total per history pair, versus
4,147,200 at full resolution. This is 84.375% fewer buffer pixels;
memory depends on format and full-resolution capture/output allocations.
It is not an end-to-end performance benchmark.

## External texture inputs in every stage

The graph rebinds existing `hs_input0` through `hs_input3` textures,
their `hs_input_resolution0` through `hs_input_resolution3` dimensions
(float4: width, height, aspect, reserved), and their
`hs_input_time0` through `hs_input_time3` values before each technique.
All stages use the same current resource snapshot; rebinding does not
decode or advance an animated image again. Missing textures sample
opaque black and report zero width and height. Check logical dimensions
before sampling a missing resource. Channel time follows the existing
shader clock rather than a media decoder clock.

The native test loads a generated 3x2 image, verifies every output pixel
after sampling the channel in all three passes, clears the input, and
restores it. This qualifies static file input and live replacement in
the graph on Linux/OpenGL. Live OBS source and independent scene capture are now also verified
in the graph and standalone source lanes on Linux/OpenGL. Audio textures,
GIF animation and other backends still need graph-specific verification.

### Live source channels

Select OBS Source in an existing channel slot. The source must already be
showing and enabled, with a nonzero size. The native capture renders the
selected source (including its normal OBS render path) into an on-demand
texture, preserving its actual dimensions. It does not activate hidden
media sources, route audio, or retain a strong reference to another scene.
Self/parent selection and scenes containing the consumer are rejected;
reentrant capture is guarded. Arbitrary nested cross-shader cycles and
capture while an effect technique is already active are not supported.
Missing or rejected resources report zero logical dimensions and use
the black fallback. Captures are limited to 128 MiB logical color
payload per slot, separate from the graph's 512 MiB allocation limit.
This is not a global VRAM limit. Transition channels retain their distinct
A/B contract; live capture in transitions is not qualified.

The live-source tests cover a changing synthetic OBS source, source resize,
hide/show, self/parent and containing-scene rejection, independent scene
capture, explicit UUID selection, restoration and removal. They verify
every output pixel in all three graph passes and in a standalone source.
Hardware camera/media behavior, HDR sampling, arbitrary graph cycles and
hidden-source activation remain to be qualified.
The four existing slots also accept shader-defined texture names and
read-only resolution/time companions using the
[native named input contract](NATIVE-SHADER-API.md#named-texture-inputs).
Names and labels are resolved before shader replacement, and each pass
uses the same existing image or live capture. The native test covers
two named image inputs in all three passes, removal/restoration,
duplicate-slot rejection without losing the old shader, switching back
to numbered inputs, and a named live standalone source.

## Resource allocation budget

Graph color-target payload is capped per filter instance at 512 MiB.
The optional shader declaration `uniform int hs_graph_budget_mib = 64;`
can request a smaller cap (integer 1 through 512). This is immutable
metadata, not a live control. The calculation reserves the full-size
input capture, both full-size compositor surfaces, a transparent pixel,
and both ping-pong textures for each persistent intermediate, or one
texture per transient physical owner, using the actual format and
rounded dimensions. Integer arithmetic rejects overflow.

The cap is a conservative logical texture-payload estimate, not a GPU
VRAM measurement or global limit. Driver allocation overhead, input
channels, ML resources, other filters and OBS's output target are not
included. An over-budget graph releases its graph targets and passes the
upstream image through without silently changing its resolution or
precision. Logging occurs once per rejection episode. When the source
size fits again, fresh histories are allocated; old state is not reused.
Existing two-buffer full-resolution 4K SDR and RGBA16F graphs fit the
default budget. Larger schedules and some 8K graphs require smaller
intermediate targets.

The budget calculator also has a dependency-free C test:

    cc -std=c17 -Wall -Wextra -Werror -Isrc scripts/test-graph-budget.c -o /tmp/hs-graph-budget-test
    /tmp/hs-graph-budget-test

The native graph runner checks rejection, recovery, repeat rejection,
and clean reset after resizing with a deliberately small 1 MiB budget.

## Included native effect
data/shaders/root/ink_reaction_buffers.effect demonstrates a
Gray-Scott-inspired reaction and diffusion state in BufferA and a
separate persistent phosphor trail in BufferB, composited with input
image using tunable defaults. It is a visual effect, not a
scientifically validated physical simulation.

## Persistent particle simulation

The installed Particle Fountain filter and [Particle Studio](PARTICLE-STUDIO.md) authoring tab reuse the named-pass scheduler: two floating-point texels per particle in a persistent state pass, a reduced-resolution sprite pass, and full-resolution composition. The particle recipe is a separate typed authoring document; the GPU pass schedule is still the existing ordered filter graph.

## Native verification
Run from repository root:

    cmake --build build_x86_64 --target hypershader --parallel 4
    scripts/verify-two-buffer-graph.sh
    scripts/verify-two-buffer-example.sh

The graph test opens the actual hypershader module, renders moving
frames through libobs and Mesa OpenGL, and checks both independently
evolving histories, per-instance isolation, and observable final
output from a user parameter. The example test separately verifies
that the real artist-facing shader compiles, loads, binds parameters,
and produces varying pixels.

The default graph test runner now also exercises the half/quarter
RGBA16F graph, previous-history access in Draw, exact last-texel access,
negative and greater-than-one data across frames, opacity changes without
losing history, odd-dimension resize and invalid descriptor pass-through. All use the real native renderer.
The runtime checks actual texture dimensions and format, not only
the requested allocation. Graph mode remains intentionally opt-in.

## Current limits
- Standalone sources are not supported. Explicitly opted-in SDR named transition graphs are supported with the separate [transition contract](TRANSITION-GRAPHS.md); legacy BufferA/BufferB graphs remain filter-only.
- The single-output hs_history feedback path is separate; graph effects
  use explicit per-pass previous textures.
- Real-time full-resolution performance, HDR correctness on other
  GPU drivers, and Windows/macOS were not established by Mesa tests.
- No automatic DAG sorting or lifetime inference, dynamic/adaptive
  per-pass resolution, general compute shaders, or spatial ML input
  integration yet.
- Graph-enabled audio/animated channels and per-pass audio
  controls need dedicated integration regression coverage.

- The budget is per-filter logical graph color payload only; aggregate VRAM admission and backend-specific overhead are not accounted for.

### Logical graph reservation telemetry (2026-12-07)

Read-only source procedure hypershader_graph_budget_v1 returns
reserved_bytes (this instance) and module_reserved_bytes (all retained
graph plans in this module). Values use the existing conservative
logical graph budget calculation, including potential compositor and
capture surfaces; they are not actual driver allocations. Graphics-
context ownership publishes on preparation and clears on rollback,
resize release, rejection, shader replacement and destruction.
Unchanged reservations do not perform atomic writes on every frame.
Readers may observe independent gauges during lifecycle changes.
No new global cap, GPU query or render-thread wait is introduced.

Verification: allocation rollback and budget C tests passed; full
native graph runner 11/11 cases and native transition graph passed.
Two actual 240x136 graph filters reported 913924 bytes each, total
1827848; after asynchronous destruction the total returned to 913924.
A 1 MiB budget fixture reported 0, 359044, 0, 359044 bytes across
rejection, reduced-size recovery, repeated rejection and recovery.
Initial destruction assertion required waiting for existing asynchronous
source references to retire, not an accounting change.

Actual combined isolated libobs probe loaded this module and
Renderloom and used Aftermarket's production diagnostic reader:
1827848 graph bytes and 130560 active cache bytes. An earlier
probe let the cache idle and correctly observed zero; actively
rendering it before reading resolved the fixture issue. No actual
VRAM cap or cross-plugin allocation exclusion qualified.
