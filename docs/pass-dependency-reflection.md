# Pass-local dependency qualification

The whole-effect uniform whitelist cannot distinguish a pure preprocessing
pass from a later temporal pass in the same effect. The native graph already
has explicit transient/persistent descriptors and interval-based allocation
owners. Transient alone is NOT a purity certificate: a transient pass can
read time, audio, history, external textures or another dynamic pass.
Moreover, a later logical transient may overwrite an earlier pass's physical
texture when the earlier interval expires.

## Verified reflection seam (OBS 32.2 OpenGL)

No private libobs struct layout is necessary. On a newly compiled candidate
inside its graphics context, with no active effect or loaded shaders:

1. Resolve the named technique using gs_effect_get_technique.
2. gs_technique_begin returns its actual pass count.
3. For every pass, begin it, inspect both gs_get_vertex_shader and
   gs_get_pixel_shader with gs_shader_get_num_params/by_idx/param_info,
   then end the pass. Union the dependency sets.
4. End the technique. Reject incomplete/unknown reflection or a busy
   graphics context. Ending clears mutable effect bindings; perform before
   installing the candidate and before binding user controls.

OBS source libobs/graphics/effect.c and effect-parser.c confirm that each
stage has its own compiled shader and parameter list, including helper
dependencies. Public graphics.h exposes the necessary functions.
scripts/verify-pass-dependencies.cpp verifies actual compiled stage reflection:
pure pass = ViewProj/image/amount (including helper's references);
state pass = ViewProj/vertex_offset/hs_pass_static/hs_pass_state_previous/hs_time;
Draw = ViewProj/hs_pass_static. Three exact matches on NVIDIA RTX 2070 SUPER
and Mesa llvmpipe. No draw or private ABI access needed. This is a probe,
not a production caching implementation; D3D/Metal not qualified.

Run:
  g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" scripts/verify-pass-dependencies.cpp -o /tmp/hs-pass-dependencies $(pkg-config --libs libobs)
  /tmp/hs-pass-dependencies
  xvfb-run -a /tmp/hs-pass-dependencies

## Conservative implementation boundary

First production candidate: direct certified SDR source, graph transient
pass with exclusive owner (no later alias), image + ViewProj + pass geometry
+ known static scalar controls only. Key on producer generation/revision,
exact relevant control words, shader generation, graph size/scale/format,
graphics context/state and workload epoch. Do not infer equality from
a repeated texture pointer. Capture upstream normally in mixed graphs at
first; only skip the certified pass's draw, never advance or skip temporal
history differently. A subsequent extension can propagate exact tokens
through the dependency DAG, admitting downstream passes only when every
input token is certified. Dynamic, unknown, feedback, aliased, expired,
external channels and side effects fail closed. No extra texture allocation
or change to interval planner in the first implementation.

On invalidation (including reset, shader swap, resource release, source
identity/generation change, unknown token or failed draw) clear certificates.
Do not store a pass token until its output succeeded and producer still
certifies the same input. Keep final Draw and history swaps intact. Count
actual technique executions and hits; mixed-graph regression must prove
animated output keeps changing, static result pixels match baseline,
source/control changes refresh, unknown revision resumes, and alias owners
cannot accidentally reuse overwritten data. Only add new GPU resources
after measuring net benefit against current reservations.

## Actual producer/consumer benchmark

Separate Sight native acceptance loads the actual generator and this branch's
483a8fe module. Real CUDA three-frame generation and Optical Halation
comparison: 20/0 source and shader draws, 20 hits, identical output,
preview and scalar update fallback/recovery. Two NVIDIA tests gave median
0.023792–0.023936 to 0.008720–0.008800ms at native 128, and
0.190128–0.190400 to 0.028688–0.028928ms at resized 1024. These are isolated
GPU source/filter render times, not full OBS frame or inference gains.
See Sight docs/native-sd-generator.md for reproducible commands.

## First graph reuse implementation (2026-11-29)

The existing opt-in "Reuse certified static composition" setting now
also admits the first named transient graph pass on Linux OpenGL if its
physical allocation has no later alias. Only a single-technique-pass
shader reflecting exactly image (texture) and ViewProj (matrix) across
the vertex and pixel stages qualifies in this checkpoint. Reflection
runs against the freshly compiled effect before metadata defaults are
applied, never in the steady render loop. An active effect or shader,
unknown uniform, persistent/aliased target, missing image or projection,
or multipass technique rejects qualification. No private graphics ABI.

The graph captures upstream every render as before; the opt-in certified
capture normalizes blend state using push/reset/pop. The producer must
be the direct filter parent and certify opaque SDR output. A separate
weak-source/provider binding and cache key cover generation/revision,
dimensions, graphics context, workload epoch, linear/framebuffer sRGB,
and cull mode. The certificate is checked before capture, after capture,
and before publication at full graph success. Only the existing
exclusive transient texrender is retained: no extra surface allocation
or change to the graph budget. Later graph passes and final Draw still
execute, and persistent ping-pong/history/frame indices advance exactly
as before. History reset, resource release, shader replacement, invalid
producer token or failed graph invalidate the certificate. No cache
reuse for scaled, HDR, caller-owned effect, comparison, or temporal
change-limiter paths. This is opt-in, not an arbitrary third-party
renderer or graphics-state equivalence guarantee.

The fixture starts two equivalent graph histories from reset and
compares all bytes in 20 complete RGBA frames. Both Mesa llvmpipe and
RTX 2070 SUPER pass:
- Pure first pass + persistent simulation: 40 -> 21 pass executions,
  19 hits, 19 changing frames, identical sequence.
- First pass reading hs_graph_frame: 40 -> 40, zero hits, identical.
- First pass with physical allocation reused by a later transient:
  60 -> 60, zero hits, identical.
- Source revision change forces both passes to execute; five frames
  without a certificate execute all passes; restoration starts fresh.
The previous module fails the new acceptance (missing stats/reuse).
Logs: /tmp/hs-exact-graph-{red,green,mesa,nvidia}.log.

Reproduce:
    scripts/verify-exact-graph.sh /tmp/hs-scope-headless-build/hypershader.so "$PWD/data"
    HYPER_EXACT_DIRECT=1 scripts/verify-exact-graph.sh /tmp/hs-scope-headless-build/hypershader.so "$PWD/data"

Counters count completed graph technique invocations, not draw calls
inside multi-pass techniques or total OBS frame time. No GPU duration
claim, no upstream capture savings, no additional VRAM claim beyond
retaining existing reservations. Scalar controls, geometry uniforms,
downstream dependency propagation, aliased storage persistence,
cross-platform qualification and full Qt build remain future work.

Existing real-libobs regression scripts completed successfully:
two-buffer graph, transient graph, aggregate graph budget, global
compositor, render scale, exact composition, and native boundary.
No install or push. Full Qt/platform suites remain outstanding.

## Scalar-dependent first-pass reuse

Fresh compiled stage reflection now also admits up to 32 distinct
float/int/bool metadata controls with explicit defaults, matching
compiled effect types and no text, input-slot, audio tag or dynamics
metadata. Built-in, hs_*, audio_*, named-input companions and
animation_playback remain excluded. A graph with scalar dependencies
bypasses reuse when modulation routes or audio mappings are active.
The key stores exact words from the existing render control snapshot;
no additional OBS settings reads or GPU allocations. Reflection is
explicitly restricted to the Linux OpenGL device.

Real libobs negative control on eb6fb0c: scalar fixture 40 -> 40,
zero hits and failed refresh/reuse acceptance. Candidate: 40 -> 21,
19 hits, 20 identical RGBA frames, 19 changing animated frames.
An additional eight-frame sequence replays float, integer and
boolean changes against uncached reference; each pair has three
pass executions (refresh once, reuse once), exact output. Both
NVIDIA and Mesa pass all four static/scalar/dynamic/alias fixtures.
The existing four exact compositor fixtures pass and settings-call
probe reports 60 draws, zero settings/value reads. Headless probe
reports its existing missing UI task handler warning; no Qt UI
qualification. Initial Mesa cleanup hit a shader-cache race; fixed
fixture by disabling Mesa disk shader cache and reran successfully.
Logs /tmp/hs-graph-scalar-{red,mesa-final,nvidia,compositor,settings}.log.
No full regression rerun on this scalar-specific delta, installation,
push, GPU-time measurement, or downstream dependency propagation.

## Transitive reuse of certified graph branches

Compile-time reflection walks the named graph in execution order.
Each candidate must be an exclusive transient allocation, with no
later alias, a single compiled technique pass, and ViewProj plus the
certified image or a previously qualified current-frame transient.
An earlier transient dependency must still be live at the consumer's
pass index. A persistent, animated, unknown, expired or aliased
dependency cannot confer eligibility. Reflection accumulates the
union of exact scalar control indices for qualified passes only;
a rejected candidate rolls back newly collected indices.

The render loop retains a bitmask of actual cache hits for this
frame. A dependent pass can reuse its existing texture only when
all its reflected transient dependencies were themselves reused.
A missing or mismatched texture forces that pass and its dependents
to render. The existing source revision, dimensions, graphics state,
workload epoch and exact scalar snapshot protect the whole qualified
set. For this conservative implementation a change to any admitted
scalar or the source invalidates the whole set, including independent
branches. Per-pass scalar invalidation is a possible refinement.
No extra textures, hash approximations, GPU readbacks or new
steady-state OBS settings calls are introduced. Normal upstream
capture, dynamic passes, final Draw and history advancement remain.

Negative control on ca88a99: five-pass graph, 100 -> 81 executions
(19 hits); new acceptance requires 100 -> 43 (57 hits). Both NVIDIA
RTX 2070 SUPER and Mesa llvmpipe passed the new five-pass fixture:
two dependent static passes, one independent static pass after a
persistent simulation, and a dynamic consumer of that simulation.
All twenty output frames matched byte-for-byte, with nineteen
changing frames. Float/int/bool changes force refresh and the next
frame reuses all three qualified passes. A second fixture animates
the first transient; its dependent pass remains dynamic, while the
unrelated static pass still reuses (100 -> 81, 19 hits, exact output).
Source change and missing/restored producer token tests also pass.
All six exact graph cases passed on each GPU backend. No claim of
equivalent GPU-time reduction, full-suite/Qt qualification or
additional platform support. Linux OpenGL, opt-in, as before.
Logs: /tmp/hs-graph-dag-{red,mesa-final,nvidia-final,compositor,settings}.log.
Existing exact compositor fixtures (4/4) and 60-draw settings-call
probe passed; the latter retains its preexisting headless UI-task
warning. Full graph regression scripts were last run on eb6fb0c,
not this delta. No installation or push.
