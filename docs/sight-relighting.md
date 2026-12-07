# Sight: Depth Relighting and Temporal Reflections

Two native hypershader filters reuse the existing source-local Sight depth
bridge. No second inference model or per-frame file IO is introduced.
Depth Relighting is single-pass; Temporal Reflections uses the native
persistent graph and has an additional texture allocation cost.

## Current behavior at a glance

| Effect | Default behavior | Optional controls |
|---|---|---|
| Depth Relighting | Single-pass lighting; reflection, occlusion and bounce strength default to zero | Contact shadows, AO, colour bounce, reflection strength, Trace Quality, matte/depth restriction |
| Temporal Reflections | Reflection-only graph with fresh results when history is ineligible | Trace Quality, history strength, clear/disable history, hit/history contribution previews |

Both effects default to Full (24 candidate march samples), with bounded
coarse modes and no live GPU budget controller. The normalized depth
ceiling and conditional Full-lattice redistribution are production
shader changes. Linked flow and certified contradiction checks constrain
temporal history; neither guarantees synchronized captures.
Hierarchical skipping and its cache are research-only and are not
loaded in OBS. See [quality controls](#optional-reflection-trace-budgets),
[hardware verification](#nvidia-hardware-follow-up), and
[offline GPU timings](#offline-gpu-timestamp-qualification). Historical
experiments below retain their original evidence and are not cumulative
claims of whole-filter speedup.

## Setup

1. Add **Sight: Depth Camera (Depth Anything)** to the camera or image.
   Select a compatible ONNX depth model and set Visualization to
   **Original source (share depth)**.
2. After the depth analysis filter in actual render order, add hypershader.
   Choose **Sight: Depth Relighting** (`root/filter.sight_relight.effect`).
   Enable **Use Sight shared snapshots (tracking, matte, text, flow, depth)**.
   Do not put an unrelated image treatment between the analysis filters
   and hypershader; it breaks the alignment contract.
3. Move Light X/Y (0–1 is inside the frame, extended to -1–2), select
   directional or point light, and adjust elevation, intensity and color.
   Point lights also have a radius. Lower ambient for dramatic lighting;
   opposing fill, rim and specular are independently controllable.
4. Set the Preview dropdown to Surface normals to inspect the inferred
   shape; increase Normal Sample Radius to reduce quantization noise or
   decrease Depth Relief for subtler gradients.

Optional **Subject only** and **Background only** require a source-local
Sight Subject Cutout producer in analysis-only Original source mode, on
the same source and upstream. Entire image needs depth only. A soft depth
band limits illumination by relative near/far depth.

## Spatial key-light control

In Shader Builder → Play, select a ready **Sight: Depth Relighting**
filter. The Key light position pad shows a schematic image rectangle
(0–1) and the existing extended coordinate range (-1–2) for off-frame
lighting. Drag the marker and release to commit both coordinates in one
native OBS settings update. Arrow keys move by 0.01; Shift+arrow by 0.1.
The existing Undo button restores the prior bounded numeric look.
The other sliders, modulation routes and A/B morph remain available.
The pad does not capture the source image, introduce another renderer,
or change the lighting shader. During dragging only the widget repaints.
Updates are guarded by the selected source UUID and compiled shader
revision; changing target or revision invalidates an outstanding drag.

2026-12-07 qualification: existing native performance-panel test
extended with two actual relighting filter instances. The original
build failed the new test because the pad did not exist. The rebuilt
module passed pending drag, atomic coordinate update, target isolation,
undo, keyboard nudges, stale drag after target switch and removal of the
pad on unrelated effects. Existing numeric looks, modulation, real PCM,
bypass and time controls passed. Existing relight OpenGL fixture passed
direction, depth/matte absence, region, alpha, normal, falloff, tint,
fill, rim, specular, occlusion, bounce and reflection checks.
These are isolated native OBS/software-GL tests, not a combined test
with a live neural depth producer. No video thumbnail, independent
multi-light placement, eyedropper, or new relighting model implemented.
The pad commits on release, not continuously during drag.
Evidence: /tmp/hs-light-pad-red.log, /tmp/hs-light-pad-final.log,
and /tmp/hs-light-pad-relight-regression.log.

## Independent fill light

Fill Light Type defaults to **Opposing key**, preserving the previous
lighting behavior and saved scenes. Select Directional or Point to
position the fill independently, including off-frame placement, elevation,
and point falloff radius. In Play, the separate Fill light position pad
appears only for independent modes. Its drag and Undo use the existing
revision-guarded settings path; changing fill position does not change
the key. Fill remains diffuse and ambient-occlusion-modulated; rim still follows
the key. Independent fill can now cast its own contact shadows.
No additional model, render pass, texture or lighting preset is required.

Qualification (2026-12-07): native OpenGL fixture initially failed
direction and point-falloff tests before implementation, then passed
those tests plus legacy mode coordinate independence, zero-strength
mode invariance, alpha preservation and the full existing relighting
fixture. The actual native performance panel with the rebuilt module
passed fill pad visibility by mode, independent movement and Undo;
all existing key pad, stale-target, modulation, PCM and look checks
passed. These are software-GL tests, not live neural depth or production
GPU throughput qualification. See /tmp/hs-independent-fill-red.log,
 /tmp/hs-independent-fill-green.log and /tmp/hs-independent-fill-panel.log.

### Independent fill shadows

Fill Contact Shadow Strength is available in independent directional and
point modes; it defaults to zero. The original opposing-key mode ignores
this setting. Key and fill have separate strengths but share the existing
reach, softness and bias controls, which remain visible for fill-only
lighting. The Fill visibility debug view shows the estimated visibility,
independent of fill intensity. The original debug indices are preserved.
The trace reuses the key's bounded height-field algorithm, including the
point-light projection limit; an active fill trace adds at most 12 depth
samples per pixel. Disabled fill skips this work except in its visibility
preview. No additional texture or rendering pass.

2026-12-07 qualification: the native OpenGL fixture failed the new
direction and visibility checks before implementation, then passed
direction, point limit, legacy mode invariance, disabled fill invariance,
visibility and alpha checks plus all prior relighting checks. Actual native
performance panel confirmed independent fill-shadow adjustment and
conditional visibility, with key shadow and the other filter unchanged;
previous spatial, modulation, PCM and look controls passed. Software GL
and synthetic depth fixtures, not live neural depth or hardware timing.
Logs /tmp/hs-fill-shadow-red.log, /tmp/hs-fill-shadow-green.log and
/tmp/hs-fill-shadow-panel.log.

### Sample a lighting color from the broadcast

Use Aftermarket's preview **Pick** tool to sample a program pixel, then
click **Use picked color** beside Key, Fill or Rim Color in Play.
The handoff uses the existing one-pixel SDR program readback; HyperShader
does not capture any additional frame. A sample is retained for the
current process and can deliberately be reused across scenes. Changing
ink color manually is not a new program sample. Picking does not change
any light until the explicit Apply action. Normal color dialogs work
without Aftermarket. Missing or invalid sample leaves settings unchanged.
This does not sample the Studio Mode preview, HDR, or intrinsic surface
albedo; it uses displayed program RGB. Numeric look Undo/A/B remains
numeric only and does not include color selections.

Verification 2026-12-07: Aftermarket isolated native OBS spatial test
26/26, including actual red pixel readback and chooser independence.
HyperShader native performance panel with optional wire-compatible
fixture provider passed missing peer, invalid sample, independent
key/fill colors, black, out-of-range rejection and all previous
performance controls. Header matches shared Synapse contract.
Actual two-module end-to-end test and live installation remain open.
Logs /tmp/am-program-color-green.log, /tmp/hs-picked-color-green.log.

## Contact shadows and ambient occlusion

Both are optional, default to zero, and use the existing height field.
The controls are grouped under **Occlusion**.

- **Contact Shadow Strength** attenuates the key diffuse and specular light,
  not the opposing fill or ambient. Twelve bounded depth samples trace
  toward the key; point lights stop at their projected position.
  **Shadow Reach** bounds the search in source pixels. **Shadow Bias**
  suppresses quantization/self-shadow artifacts; **Shadow Softness**
  softens the height-intersection threshold (not true area-light penumbra).
- **Ambient Occlusion Strength** attenuates ambient and opposing fill.
  Eight directions with two radii each compare nearby height samples to
  the local tangent plane, reducing self-occlusion on flat sloped surfaces.
  **Occlusion Radius** is in source pixels; **Occlusion Bias** suppresses
  small deviations from the plane.
- **Key visibility** and **Ambient visibility** preview the respective
  estimated visibility in grayscale. White is unoccluded, black is
  maximally occluded. The previews ignore the strength sliders but obey
  the depth band/region selection and overall bypass rules.

A starting point for a portrait is shadow strength 0.35, reach 48 px,
ambient occlusion strength 0.25, radius 24 px. Tune to the input size
and depth resolution. Disabled effects skip their additional sampling;
with both enabled the shader uses at most 28 additional depth taps per
pixel, in the same rendering pass. Actual frame-rate cost depends on
hardware and source resolution; no throughput benchmark is claimed.

## Local colour bounce

**Colour Bounce Strength** (default 0) adds an artistic indirect-colour
gain to nearby receivers. The same 16 depth taps used by ambient
occlusion find surfaces above the receiver's tangent plane. The strongest
near/far contributor in each direction supplies bounded source RGB;
transparent donor pixels contribute no colour. The donor lookup is snapped
to a source texel centre to avoid interpolating hidden RGB at transparent
boundaries. The **Occlusion / Bounce Radius** and **Occlusion / Bounce Bias**
are shared, always visible controls. Bounce works independently of ambient
occlusion, with at most eight additional colour fetches when enabled.
The **Colour bounce** preview displays the estimated contribution.

Start with strength 0.3–0.6 on a portrait with a nearby coloured object.
This uses already-lit display RGB, not recovered albedo, linear radiance
or a physically correct multi-bounce solution. It cannot recover hidden
surfaces; depth discontinuities and sampled donor changes can cause
artifacts. The receiver's existing matte/depth band and effect mix apply;
source alpha and existing zero-strength defaults are preserved.

The controlled GPU-shader probe verifies donor colour, locality, strength,
preview, region isolation, bypass, alpha, flat-plane safety and hidden-RGB
invariance. The six-frame translated colour-bounce fixture measured
median follow 0.99991 and zero aligned residual change on Mesa llvmpipe.
The isolated OBS filter-chain probe using the actual Depth Anything V2
model also verified bounce activation and removal, existing AO/shadow
behavior and UI controls (CPU inference and software GL, synthetic source).
No live footage, subpixel-motion stability or hardware throughput claim.

## Approximate screen-space reflections

**Reflection Strength** defaults to zero. With a nonzero strength, the
shader reflects an orthographic view direction about the existing
height-field normal, then searches the visible relative-depth map for
a bracketed intersection. It takes at most 24 march samples, four
refinement samples and one final depth check, plus one source-colour
fetch for a hit. There is no additional render pass or inference model.

- **Trace Quality** selects Full, Balanced, Economy or Resolution adaptive. Full remains the default; see [the trace budgets](#optional-reflection-trace-budgets).
- **Reflection Reach** limits the search distance in source pixels.
- **Intersection Tolerance** bounds the residual in the scaled relative
  height field. This is not a metric thickness.
- **Reflection Roughness** attenuates the contribution as roughness
  increases. It is an artistic uniform coherence control, not material
  inference or a physically based roughness blur.
- **Reflection confidence** preview visualizes the estimated hit confidence
  independently of strength. Missing or out-of-frame hits contribute
  nothing. Confidence fades near screen edges and the reach limit.

The trace rejects flat, near-vertical and inward directions that do not
give usable outward screen-space rays, avoids immediate self-hits by
requiring a clear sample before a crossing, and excludes transparent
donors. It blends bounded photographed RGB on the selected receiver
subject to the existing matte, depth band, alpha and overall effect mix.
Thin targets can be missed; discontinuities can produce false hits;
unseen geometry, material properties and true mirror appearance cannot
be reconstructed from a monocular relative depth map. No temporal history,
off-screen cache, physically based roughness or hardware ray tracing is
claimed.

A practical starting point is strength 0.4, roughness 0.2, reach 96 px.
Adjust Depth Relief and Normal Sample Radius for the scene: shallow
inferred slopes may have no eligible hit at the existing defaults.
The actual Depth Anything V2 synthetic source probe used relief 1.25,
normal radius 6 px, edge tolerance 0.20 and reach 160 px, comparing
matched disabled/enabled frames before restoring the original settings.

Qualification (2026-12-03): 11 native reflection assertions passed,
including direction reversal, transparent donors and boundary confidence
(interior 255, near edge 135, outside 0). Six translated paired shader
frames gave median follow 0.99895, effect MAE 0.03178 and zero aligned
residual change. Isolated real OBS + Depth Anything V2 filter-chain
activation, removal and conditional controls passed. Existing occlusion,
bounce and relight acceptance tests also passed. All rendering in this
pass used Mesa llvmpipe, with CPU inference for the model probe; no
RTX timing, live-camera or full-suite claim.

## Optional temporal reflection graph

**Sight: Temporal Reflections** is a separate reflection-only effect. Use
it instead of the single-pass relighting reflection feature when you want
conservative history acceptance. Both effects share the same height-field
intersection implementation. This avoids changing the single-pass
relighting effect's allocation or default behavior.

Add Sight Depth Camera in analysis-only mode upstream. For temporal
history, also add Sight Spatial Motion upstream in analysis-only mode
and enable shared Sight snapshots in hypershader. Use only analysis
filters between the source and consumer; an unrelated image treatment
can break coordinate alignment. Without eligible motion the shader still
renders current reflections, not stale history. History Strength defaults
to 0.5; Clear / disable history turns blending off while checked.

The existing ordered graph owns two full-resolution RGBA16F ping-pong
passes: hit UV/receiver depth/confidence, and resolved RGB/confidence.
Four persistent surfaces consume approximately 63.3 MiB of logical color
storage at 1920x1080, excluding the shared capture, compositor, depth
and flow textures and graphics-driver overhead. No extra inference model
or CPU readback in production.

History is considered only on a new Sight flow sequence whose explicitly
reported predecessor equals the previous successful graph render's flow
sequence; repeated or
absent motion, first graph frame, disabled effect, missing hit, or weak
flow use fresh results. Both the receiver and reflected donor use their
own backward displacement. The prior hit must agree with the donor
prediction within 1.5 source pixels, and its receiver depth within
0.035 normalized depth. Both flow confidences must be at least 0.65,
with coverage at least 0.2. Colour disagreements above 0.16 reject
history; accepted RGB is clamped to the current sample +/-0.06 before
blending. The current hit's confidence is never replaced by historical
confidence. This cannot preserve a vanished hit or revive a transparent
donor. These thresholds are conservative heuristics, not a material or
world-space identity test.

Sight flow describes a pair of source captures, while the graph retains
the previous successful render. These are not guaranteed to be the
same pair, and neural depth is an independent snapshot. Thus this is
bounded, evidence-gated blending, not exact reflection reprojection,
continuous accumulation, or a demonstrated live flicker reduction.
Missing history evidence may reduce smoothing even on a stable scene.
The single-pass option remains preferable for low-overhead use.

Verification:

```sh
scripts/verify-sight-reflection-history.sh
scripts/verify-sight-relight-temporal.sh
# Existing real model harness; pass the new effect as the sixth argument.
scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL data/shaders/root/filter.sight_temporal_reflections.effect
```

2026-12-03: actual libobs/OpenGL resolve technique with controlled hit
metadata and motion passed translation, independent donor motion,
clamping, resets, receiver depth, donor mismatch, weak motion, colour
change, missing hit, out-of-bounds history, missing prior hit and
transparent donor checks. Existing single-pass temporal fixtures
passed after sharing the trace. The actual Depth Anything V2 filter
chain with the production graph renderer passed reflection output, UI,
disable/re-enable, depth loss/recovery and dry output checks (44 live
graph pass draws observed). That graph test did not supply real motion;
actual Sight flow-to-history blending on moving footage and RTX
throughput are not yet qualified. Tests used Mesa llvmpipe and CPU
model inference.

### Actual Spatial Motion qualification

The **History contribution** preview displays the maximum absolute RGB
difference between resolved history and the current reflected donor,
amplified 16 times with a 0.002 normalized-value deadband. It shows
actual colour contribution (not mere eligibility). Missing hits, missing
or repeated flow give black. This diagnostic does not feed back into
the graph; normal rendering is unchanged.

Opt in to the moving-source extension of the real model test:

```sh
SIGHT_TEST_REFLECTION_MOTION=1 scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL data/shaders/root/filter.sight_temporal_reflections.effect
```

The isolated graph uses the actual Sight Depth Anything V2 and Spatial
Motion (DIS) filters, a translated textured synthetic source with mild
brightness variation, and the production hypershader module. The test
requires real published displacement, nonzero history contribution in
the preview and black output after disabling motion. Three consecutive
runs on 2026-12-03 passed: each observed 31 moving flow publications;
history contribution was visible in 1, 2 and 3 of 384 explicit capture
samples, respectively, with a peak of five pixels per sample. OBS can
also render between the explicit test captures. All three runs rejected
history when the motion filter was disabled. These are integration
observations, not coverage of all rendered frames or a quantitative
flicker reduction result. The exact relationship between asynchronous
flow/depth capture pairs and graph frames remains unqualified.

### Linked motion provenance

The graph now exposes `hs_sight_flow_linked_step` separately from the
existing `hs_sight_flow_step` used by artistic Flow Echo and Sparks
effects. Reflections require the linked variant. hypershader reads the
existing Sight `sight_flow_linked_v1` procedure when requested; a missing
procedure, unavailable snapshot, unknown predecessor, repeat, rewind
or predecessor mismatch cannot authorize reflection history. Numeric
sequence adjacency is not required because sequence IDs are process-wide.
The single-pass uniform binding is always false. A shader running on an
older hypershader runtime defaults the new uniform to zero.

This verifies flow-snapshot continuity, not exact source-frame identity.
In particular, a prior graph render may be newer than the capture named
by that flow sequence; asynchronous neural depth is not linked by this
check. Keep the current donor, depth and colour gates. Capture
synchronization remains a separate unresolved problem.

Qualification: predecessor helper regression (including gaps and legacy
providers), native libobs history resolve, and a fresh non-Qt, no-ML
hypershader module build passed. The actual Depth Anything V2 + DIS
moving-source test against that module observed 31 moving publications,
one history-contributing sampled frame (peak five pixels), and zero
history after disabling motion; all graph activation/recovery checks
passed. No evidence of improved flicker or exact frame alignment.

Conservative acceptance is sparse on this fixture. Do not loosen the
gates merely to raise acceptance; next investigate capture identity
and temporal quality on representative sequences. Tests used CPU
inference and software OpenGL, not hardware timing.

### Capture timing evidence

Sight commit `b6ad2e8` adds optional CPU snapshot timing procedures
`sight_depth_timed_v1` and `sight_flow_timed_v1`, including the previous
capture time and OBS video tick for flow. The existing interop structs
remain unchanged. Run the moving-source probe with both
`SIGHT_TEST_REFLECTION_MOTION=1` and `SIGHT_TEST_CAPTURE_TIMING=1`
using a Sight build that implements these procedures.

The test verifies stable timing for repeated sequences, ordered
timestamps, agreement between the measured flow interval and the
two capture timestamps, and unavailable flow after disable. The red
test with the old producer returned no timed pairs. The rebuilt
producer and native hypershader graph passed: 376 paired CPU snapshot
observations, 169 sharing an OBS video tick, 157 depth updates, 67 flow
updates, median absolute capture skew 26 ms, median depth capture age
53 ms and median flow capture age 72 ms. History contribution remained
sparse (one explicitly sampled frame, peak five pixels).

These are sampled CPU publications, not the timestamps of the GPU
textures actually bound in a particular draw. Repeated observations
can include the same snapshot; matching video ticks do not prove
identical source content. No synchronization, delay buffer, changed
history acceptance rule, or demonstrated flicker reduction is claimed.
The next step is to associate exact sampled depth/flow sequences and
render capture identities with the graph's retained state; do not
infer that identity from timing proximity alone.

### Render-graph provenance

Sight commit `7ac497a` exposes timing for an independently pinned depth
texture via `sight_depth_gpu_timing_v1`. hypershader records the actual
borrowed or private depth sequence, its capture tick when available,
the bound flow sequence and both flow capture ticks, and the OBS video
tick of the successful graph draw. These records rotate only on graph
success and clear on graph reset. The new
`hypershader_graph_provenance_v1` diagnostic returns the current and
previous completed graph records. Call while holding the same OBS
graphics context as the renderer and a live source reference; no
texture handles are returned. This is retained graph state, not a
heartbeat or a claim that a shader branch sampled every bound texture.
Missing resources or unprovided timing are zero. Timing queries are
enabled for the linked-flow temporal shaders; older producers retain
the ordinary sequence-only path.

The actual model integration probe now also supports
`SIGHT_TEST_GRAPH_PROVENANCE=1`. It checks the graph's borrowed
sequence and capture tick against an independent v2 lease held during
rendering, rejection of wrong/released leases, previous-record
retention, private CPU upload, and zero depth provenance on loss.
With the moving-source and capture-timing flags also enabled, the
probe compared graph-bound motion metadata to the producer only
when their sequences matched.

2026-12-03, freshly rebuilt Sight and headless hypershader, CPU Depth
Anything V2 and Mesa software GL: all tests passed. Of 370 sampled
graph records with both capture ticks, 175 shared a depth/flow tick.
284 observations matched the published flow sequence and verified both
endpoint ticks. None of the 370 paired observations matched both
flow endpoints to the current and previous graph render ticks.
The separate producer-head sample had 377 pairs and 181 matching ticks.
History contributed in six explicit capture samples, peak five pixels;
this is not evidence of improved temporal quality. The native history
resolve and all three existing translated relight acceptance tests
also passed.

These observations establish a render-tick mismatch on this fixture,
not source-content identity: an unchanged source can be drawn across
several ticks. A graph can also draw more than once per tick. No
buffering, synchronization gate, changed blending behavior or
hardware performance improvement is claimed. Use the measured
provenance when deciding whether to add a source-revision contract
or bounded aligned-history path; do not simply widen the history
acceptance thresholds.

### Certified graph input and resource correspondence

For cooperating tick-latched opaque SDR sources, the graph can now
compare actual input content revisions with the bound depth map and
both flow endpoints. Sight commits `0ec0560` and `e749a1c` supply the
source-lifetime match procedures and analysis path policies. The
graph checks the actual render target, bounded upstream path, source
generation/revision and analysis output policies before and after
capturing its input. Only the direct cooperating source, direct
analysis depth or flow link, and Depth -> Spatial Motion chain are
eligible. Unknown effects, non-analysis previews, HDR, caller-owned
effects or missing evidence do not certify input. The renderer still
draws normally in all cases.

The diagnostic `hypershader_graph_content_v1` (same graphics ownership
and source lifetime requirements as graph provenance v1) reports
generation/revision pairs prefixed `input`, `depth`, `flow`,
`flow_previous` and `previous_input`, plus `depth_borrowed`,
`depth_matches_input` and `motion_matches_inputs`. Read only if
available. Zero pairs indicate unknown evidence. Depth/flow pairs are
accepted only when the producer confirms the exact bound sequence and
source lifetime; a newer CPU publication cannot certify an older
texture. A weak source reference ties retained input to its lifetime,
is updated only after successful graph execution, and is released on
reset. Previous input identifiers alone are not globally comparable.
The motion comparison requires the same source lifetime, matched
current and previous depth, matching endpoint content revisions and
consistent flow endpoint binding. It is a content correspondence
diagnostic, not the linked-flow step or a guarantee that history
was used. Even repeated stationary flow can match unchanged content.

The optional work is requested by linked-flow graphs and resource
identity queries run only on a certified path. The current CPU query
may copy the bounded snapshot if the producer advanced since upload;
such evidence is discarded, not used to certify the bound map. No
additional texture, GPU readback, intentional frame buffering or
worker wait is introduced. Metadata query overhead is not benchmarked.
The existing GPU borrow path is unchanged; the full depth+motion
fixture uses CPU-uploaded depth, with direct GPU depth tested separately.

To reproduce the native integration with cooperating source:

```sh
SIGHT_TEST_CONTENT_PROVENANCE=1 scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL data/shaders/root/filter.sight_temporal_reflections.effect
```

Use this flag separately from the noncooperating moving-source fixture.
The probe passed all seven checks: exact borrowed GPU depth, private
CPU depth, settled content correspondence through Depth -> Motion,
a tick-latched five-pixel source translation followed by settled
revision 2, visual preview rejection and return to analysis,
certificate withdrawal, and recovery. Both modules were freshly
built; Depth Anything V2 used CUDA in this run, DIS ran on CPU and
OBS graphics used Mesa software OpenGL. The existing graph timing
probe, graph target reset/rollback test, native history resolve,
three translated relight acceptance tests and five focused Sight
regressions also passed.

At the diagnostic-only checkpoint, blending and admission rules were
unchanged. That test qualified settled correspondence, not a continuously
moving synchronized history pair or flicker reduction. The later
[contradiction veto](#certified-contradiction-veto) uses this evidence
without requiring certification from ordinary video.

### Certified contradiction veto

The reflection graph now binds the optional `hs_sight_content_conflict`
uniform on every pass and final composition. A known mismatch between
certified current input and bound depth or flow, previous input and its
depth or flow predecessor, or two different certified source lifetimes
rejects historical reflection color. Fresh reflections remain available.
A missing certificate is not a contradiction; uncertified ordinary
video and older producers retain the existing linked-flow, receiver,
donor, depth, confidence and color gates. Older shader runtimes default
the optional veto to zero. Matching content does not bypass any of the
existing gates or prove synchronized frame history.

The graph content diagnostic adds `content_conflict`. It reflects
contradicting evidence for the actual completed draw, not merely an
unavailable certificate. The native shader resolve test demonstrates
identical fresh output on a veto and restoration of ordinary blending
when the veto clears. The actual cooperating source integration
observed a content mismatch during a tick-latched translation and
verified the diagnostic, then recovered a matching settled pair.
No measured flicker improvement, hardware rendering throughput or
continuously moving certified reprojection is claimed.

## Optional reflection trace budgets

Both Sight reflection effects share the **Trace Quality** control.

| Mode | Stored value | Candidate march cap |
|---|---:|---:|
| Full (default) | 0 | 24 |
| Balanced | 1 | 16 |
| Economy | 2 | 8 |
| Resolution adaptive | 3 | 24, 16, 12 or 8 |

Adaptive uses full-frame pixel count: up to 1,036,800, 1,555,200,
2,073,600, and above, respectively. These counts are not total
texture fetches. Unknown values fall back to Full.
Current tracing terminates beyond the normalized depth ceiling;
when a coarse budget can cover the entire reachable Full lattice,
it uses Full spacing rather than wasting samples beyond that limit.
Otherwise the original coarse spacing remains. See the
[termination](#exact-upper-height-ray-termination) and
[redistribution](#recover-full-lattice-samples-within-the-coarse-budget)
sections. Intersection confidence and four-step refinement are unchanged.
Through 1080p this caps candidate sampling at roughly 24.9 million
taps per frame before early exits. At higher resolutions the eight-step
floor is a quality limit, not a fixed work cap. Normal reconstruction,
refinement and the remaining passes are outside this budget.
No graph allocations, inference cadence or capture latency are changed.
Missing depth still bypasses the effect. Neither preset nor adaptive
quality is a frame-time controller.

The actual local OpenGL timer retrieval may block waiting for a query
result. Do not use it as an unqualified live feedback loop. The offline
probe measures synchronized hit-pass rendering plus RGBA8 readback
and host copying, with three warmup rounds and nine interleaved measured
samples per mode. The probe uses the real shared shader and hits pass,
with deliberately narrow raised donors in repeated shallow ramp
geometry. It verifies selected caps through an additional test-only
technique, checks missing-depth behavior and 540p Full/adaptive
identity, and compares hit masks to Full (not to physical ground truth).

Historical initial budget experiment (before termination and sample redistribution), measured on Mesa llvmpipe, 2026-12-03:

| Resolution | Full ms | Balanced ms | Economy ms | Adaptive ms |
|---|---:|---:|---:|---:|
| 960x540 | 3.057 | 2.679 | 2.038 | 3.146 |
| 1920x1080 | 13.454 | 11.637 | 8.604 | 10.309 |

| Resolution | Balanced hit IoU | Economy hit IoU | Adaptive hit IoU |
|---|---:|---:|---:|
| 960x540 | .6207 | .2500 | 1.0000 |
| 1920x1080 | .7879 | .3636 | .5758 |

The initial 1080p adaptive trace saved 23.4% in this historical offline measurement but
missed many thin targets; Full remains the default for both effects.
These are synchronized software-renderer pass/readback measurements,
not GPU-only timing, end-to-end OBS frame time or live-footage quality.
The benchmark is reproducible with:

```sh
scripts/verify-sight-reflection-budget.sh
scripts/verify-sight-reflection-budget.sh 1080p
```

Both real-model filter chains passed using the installed hypershader
module with the updated repository shader data and actual CUDA Depth
Anything V2 inference. The native quality controls, existing reflection
history and three translated relighting acceptance tests passed. No
claim of a hardware timing controller or improved temporal quality.

## Research: conservative native-depth tile skipping

The test-only hierarchy prototype in
`scripts/fixtures/sight_reflection_hierarchy.effect.inc` computes an upper
bound for each native depth texture's 8x8 tile using a one-texel halo
for bilinear interpolation, including partial edge tiles. Bounds are
stored in RGBA16F with a small upward rounding allowance. A rising
orthographic reflection ray can skip groups of up to four original
march positions only when they remain inside the same tile and the
upper bound is strictly below the first ray sample. The last skipped
sample becomes the clear bracket endpoint. This preserves the original
discrete Full march rather than creating new hits or changing quality.

Reproduce the native libobs qualification:

```sh
scripts/verify-sight-reflection-hierarchy.sh
scripts/verify-sight-reflection-hierarchy.sh odd-depth
scripts/verify-sight-reflection-hierarchy.sh full-depth
```

The probe compiles the untouched production shader separately from
the experiment. It compares three modes: original, injected code
disabled, and enabled with bound construction on each draw. The
source is 1920x1080, depth is GS_R8, and the hit metadata and
readback use the actual graph's GS_RGBA16F format. Three phases
exercise narrow donors, translated patterns, and sparse near-depth
outliers. The bounds check examines every output pixel; a separate
shader probe counts potential multi-sample skip groups along rays,
not actual executed skips. All nine cases had zero sampled bound
violations, nonzero group opportunities, and byte-identical hit
metadata in all three modes, including every measured repeat.
This is fixture evidence, not a general proof across all hardware
or all floating-point boundary cases.

Initial comparison used the same texture for depth and the inactive
bounds binding in the baseline, changing OpenGL sampler behavior.
Using distinct textures and a separately compiled production shader
removed that confound. The actual R8/RGBA16F results on llvmpipe
(2026-12-03; synchronized pass + readback + host copying, 18
interleaved measured samples per mode across three phases):

| Depth texture | Original ms | Injected disabled ms | Enabled + build ms |
|---|---:|---:|---:|
| 320x180 | 21.984 | 20.222 | 25.137 |
| 317x179 | 20.856 | 20.033 | 23.670 |
| 1920x1080 | 17.637 | 17.105 | 28.443 |

The enabled traversal was slower in all three configurations.
The timing includes host copying, is subject to concurrent system
load, and is not a GPU-only measurement. The RTX 2070 SUPER was
busy with other work, so no hardware timing was attempted. Do not
promote this implementation to the production render path on
these results. No extra pass, allocation, setting, or production
shader change is introduced by this experiment. A future candidate
could reuse bounds by exact depth resource identity and use cheaper
tile-exit traversal, but must include construction/retirement costs
and compare against the separately compiled production shader on
hardware. This prototype does not improve Economy/Adaptive hit
retention or provide exact continuous intersections.

### Follow-up: exact-resource cache and simpler traversal

The research harness now retains one tile bounds texture across draws
with the same explicit depth resource key (producer lifetime, published
sequence, dimensions and format). Unknown identity never authorizes
reuse; invalidate before construction and publish only on success.
The fixture supplies these identities alongside actual depth uploads.
This is a test-only cache policy, not an implementation of live Sight
lease ownership or a production allocation. The native probe exercises
fresh sequence changes, explicit invalidation, a replacement producer
with identical sequence, and repeated unchanged content. The separate
C++ policy test covers format/dimension changes and unknown identities.

The simpler traversal tests the last lattice point of a group of at
most four, then falls back to two or an ordinary sample. It never
skips an unproven sample. Both cached variants match the original
production shader byte for byte in RGBA16F on all nine cases and
measured repeats. Each size run reported 42 bound builds (including
intentional uncached draws and diagnostics) and 54 cache hits.

Five-mode interleaved comparison, same three phases and 18 measured
samples per mode, Mesa llvmpipe, 1080p source:

| Depth texture | Original ms | Injected disabled ms | Rebuild ms | Cached ms | Cached + simpler ms |
|---|---:|---:|---:|---:|---:|
| 320x180 | 24.989 | 20.618 | 27.982 | 30.450 | 29.658 |
| 317x179 | 24.310 | 22.430 | 32.456 | 29.702 | 29.913 |
| 1920x1080 | 23.866 | 22.319 | 43.604 | 45.277 | 40.716 |

The cached simpler variant still took approximately 19%, 23% and
71% longer than the original in this run. Reuse reduces construction
frequency but does not remove per-ray bound lookup/exit overhead.
These synchronized draw/readback/host-copy medians are noisy under
concurrent workloads; the cached mode is not consistently faster
than rebuilding in this measurement. The RTX was at 100% utilization
with other work, so no hardware timing was attempted. No production
shader, settings, resource retention or rendering behavior changes.
Do not integrate this hierarchy merely because it is correct.
Next investigate a cheaper early termination bound or targeted
refinement of coarse samples, with measured hit retention versus
Full and actual hardware cost when a quiet device is available.

### Exact upper-height ray termination

Unlike the tile hierarchy, normalized depth already supplies a
global upper bound without allocating or sampling another texture.
For a positive-rise ray, an intersection is impossible beyond
`((1-d)*relief + 0.0001)/rise`. The trace clips only its march
termination to that limit. Reach, original sample spacing, bracket
refinement, donor and confidence calculations remain unchanged. The
small positive margin avoids prematurely rejecting near-boundary
samples. No new uniforms, resources, or runtime code are necessary.

The native `scripts/verify-sight-reflection-termination.sh` probe
compiles a pinned pre-change shared shader (commit `cf44439`) and
the new shader independently. Four scenes (narrow targets,
near-maximum depth, sparse outliers and diagonal slopes with
different relief/radius/reach), all four quality modes, and three
R8 depth sizes yielded 48 byte-identical RGBA16F hit comparisons.
The test-only eligibility technique also identifies rays with at
least one lattice position beyond the new bound. Full-quality
timed repeats likewise matched the original. Reproduce with:

```sh
scripts/verify-sight-reflection-termination.sh
scripts/verify-sight-reflection-termination.sh native
scripts/verify-sight-reflection-termination.sh odd
```

| Depth texture | Original ms | Bounded ms |
|---|---:|---:|
| 1920x1080 | 17.950 | 16.257 |
| 320x180 | 21.196 | 17.925 |
| 317x179 | 33.032 | 29.823 |

These are llvmpipe 1080p synchronized trace/readback/copy medians
(24 interleaved measured samples per variant across four scenes),
not GPU-only or end-to-end latency. Concurrent system workload
affects absolute timing. The RTX was occupied; hardware gain is
unverified. The existing native reflection, history, three
translated temporal tests, quality budget probe and release
packaging tests passed. No claim of continuous ray intersections
or recovered coarse-mode misses from this termination alone.

### Recover Full lattice samples within the coarse budget

The ceiling also provides an opportunity to improve Balanced, Economy
and Resolution adaptive without increasing their maximum march count.
When the entire reachable Full sample lattice fits in the selected
budget, use the original Full stride; otherwise preserve the original
coarse stride. In particular, if the sample at index `steps` is
strictly beyond the termination limit, indices 0 through steps-1
suffice to reproduce the Full march. Full mode itself is unchanged.
Reach, fade, intersection confidence and four-step refinement are
unchanged. No extra hierarchy, pass or GPU allocation.

The same native probe has a `refinement` mode, comparing the current
shader to the separately compiled termination-only checkpoint
`1ebf452`. A diagnostic technique identifies rays with changed
spacing. Every selected pixel must have identical RGBA16F hit metadata
to Full; every unselected pixel must match the former coarse output.
The Full output must also remain identical. All 36 coarse comparisons
and 12 Full comparisons passed across the three depth sizes and four
scenes. No previously retained Full hit was lost. These counts sum
across modes/scenes, not distinct pixels or ground truth.

| Depth texture | Recovered Full-reference hit pixels | Prior adaptive ms | Refined adaptive ms |
|---|---:|---:|---:|
| 1920x1080 | 34,627 | 16.494 | 16.508 |
| 320x180 | 116,830 | 15.691 | 16.504 |
| 317x179 | 80,529 | 14.119 | 14.388 |

For example, the near-ceiling scene with 320x180 depth improved adaptive
hit IoU from 0.6024 to 0.8675; the corresponding Balanced and Economy
masks reached 1.0. Other scenes were unchanged where the full lattice
did not fit. The improvement is a better use of the existing cap,
not a claim that actual tap count or rendering time never rises.
Measurements include synchronized readback/copy and concurrent CPU
load; hardware benchmarking remains unqualified.

```sh
scripts/verify-sight-reflection-termination.sh refinement
scripts/verify-sight-reflection-termination.sh refinement native
scripts/verify-sight-reflection-termination.sh refinement odd
```

Without the refinement argument, the script pins both pre-termination
and termination-only checkpoints to preserve the original experiment.
With refinement, the current working shader is compared to the latter
checkpoint. These historical probes require the named commits in
the local Git history. The current native relight, three translated
temporal acceptance tests, history resolve, 540p/1080p budget probes
and release packaging passed again. Actual model integration was not
rerun in this pass; the GPU was already occupied. No installed module
or shader data was changed.

### NVIDIA hardware follow-up

On the RTX 2070 SUPER (NVIDIA OpenGL, actual local X display),
all 48 termination comparisons and all 48 refinement comparisons
passed. The same equality criteria apply within each backend; no
cross-driver byte equality is assumed.

| Depth texture | Original Full ms | Termination Full ms | Prior adaptive ms | Refined adaptive ms | Recovered Full-reference hits |
|---|---:|---:|---:|---:|---:|
| 320x180 | 3.345 | 3.397 | 3.274 | 3.325 | 89,428 |
| 317x179 | 3.169 | 3.018 | 3.105 | 3.175 | 75,420 |
| 1920x1080 | 3.168 | 3.223 | 3.675 | 3.586 | 34,627 |

The aggregate 199,475 recovered hit pixels sum across scene/mode
comparisons, not unique pixels. Zero previously retained Full hits
were lost. Synchronized pass/readback/copy timings differ only
slightly; concurrent desktop work and readback prevent a claim of
consistent hardware speedup or GPU-only timing.

Both current effects passed native real-model integration with
installed Sight/hypershader modules, repository shader data, actual
CUDA Depth Anything V2 inference and NVIDIA GL. The first relight
run failed its existing contact-shadow assertion (reflection, bounce,
and other checks passed), then passed on retry. The installed baseline
also passed the shadow assertion, but lacks the newly added quality
control, so the current harness correctly rejected its UI check.
The temporal content-provenance path passed twice. The isolated
hardware route is explicit and opt-in:

```sh
SIGHT_TEST_HARDWARE_GL=1 scripts/verify-sight-reflection-termination.sh refinement native
SIGHT_TEST_HARDWARE_GL=1 SIGHT_TEST_CONTENT_PROVENANCE=1 scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL data/shaders/root/filter.sight_temporal_reflections.effect
```

An existing X display is required. Confirm the adapter in the
libobs startup log. The default software/Xvfb path is unchanged;
the six-argument model harness and hardware termination probe use
temporary HOME and XDG_CONFIG_HOME directories. No installation,
render-path changes, or changes to normal OBS settings are made.

### Offline GPU timestamp qualification

The termination/refinement probe also accepts `gpu-timing` to
measure the OpenGL timestamp interval surrounding the actual hits
technique, separately from the synchronized CPU/readback interval.
The query ends before staging, and results are retrieved after
readback. This explicitly OpenGL-only harness converts nanoseconds
to milliseconds; the installed OpenGL backend does not allocate
a timer-range object. Failed/zero queries or missing samples fail
the opt-in timing qualification. Timing disabled remains the
default. No timer retrieval or synchronization was introduced
into the production OBS render path.

On the RTX 2070 SUPER, four scenes, six interleaved measured
samples per scene/variant, 24 samples per aggregate median:

| Depth texture | Original Full ms | Termination Full ms | Prior adaptive ms | Refined adaptive ms |
|---|---:|---:|---:|---:|
| 320x180 | 0.3850 | 0.3782 | 0.2744 | 0.2758 |
| 317x179 | 0.3871 | 0.3773 | 0.2645 | 0.2703 |
| 1920x1080 | 0.4126 | 0.4043 | 0.2713 | 0.2785 |

All six runs produced their full sample counts, retained the
previous correctness checks and recovered the same 199,475
Full-reference hit pixels in the refinement comparisons.
Termination showed a modest 1.8–2.5% median reduction in the
measured draw interval. Refinement added 0.0014–0.0072 ms to the
adaptive interval in these fixtures. These are timestamps around
one shader technique, not whole-filter, inference, graph,
presentation or end-to-end latency; GPU scheduling and command
submission can affect the interval, and concurrent workloads
remain a confound. No statistical or hardware-general speedup
claim is made. The native software default regression passed
without instrumentation.

```sh
SIGHT_TEST_HARDWARE_GL=1 scripts/verify-sight-reflection-termination.sh native gpu-timing
SIGHT_TEST_HARDWARE_GL=1 scripts/verify-sight-reflection-termination.sh refinement native gpu-timing
```

The report includes min/median/max per scene and aggregate.
Do not use this blocking query pattern as a live adaptive
controller.

## Suggested looks

- Soft portrait: point key, warm key color, ambient 0.7, opposing cool fill
  0.25, low relief and modest mix.
- Dramatic side light: directional, Light X at 0 or 1, lower elevation and
  ambient, opposing fill near zero, slightly raised relief.
- Colored accent: point key, saturated color, smaller radius, target a depth
  band or the subject. Keep ambient around 1 to retain existing illumination.

## Geometry and limitations

Sight supplies per-inference normalized inverse depth, higher is nearer.
The shader interprets it as an orthographic height field. Four depth taps
estimate slopes; discontinuity-aware one-sided differences reject samples
across strong edges, and low-confidence slopes taper toward a flat normal.
Normals are calculated in aspect-correct screen space. Directional and
soft point lighting use those normals; opposing fill, grazing-angle rim
and optional Blinn-style specular add artistic control. All color changes
are applied to the existing photographed RGB, not to recovered albedo.

This is depth-driven relighting, not a metric 3-D reconstruction, a full
scene shadow raytracer, an intrinsic image decomposition, or a way to
remove the original lighting. Screen-space shadow rays cannot see outside
the frame or behind visible surfaces, may miss thin occluders at coarse
sampling distances, and use relative depth rather than metric geometry. It cannot recover occluded surfaces. Model noise, depth
normalization drift and inference latency can affect visual stability.
The matte and depth are independent snapshots, not synchronized inference.

Missing depth or a required missing matte returns the original image.
Zero effect mix also bypasses exactly. Source alpha is preserved.

## Verification

- `scripts/verify-sight-relight.sh`: isolated OBS/OpenGL GPU fixture verifies
  slope orientation, light movement, point falloff, alpha, absent signal,
  zero mix, normal preview, silhouette discontinuities, subject/background,
  missing matte, colored key, fill, rim, specular and depth band. Additional
  occlusion cases verify directional shadows, receiver isolation, point
  light termination, local AO, both previews, alpha, flat/slope safety.
- `scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL`:
  loads the actual modules and local Depth Anything V2 model, checks rendered
  changes, light movement, conditional controls, independent shadow/AO
  activation, depth loss/recovery and zero mix.
  Requires compatible module runtime dependencies in the loader path.
  The verified fixture is a synthetic input image, not live camera footage.

The native GPU tests and model-backed filter-chain test ran on OBS 32.
No separate OBS 33 or interactive live-camera verification is claimed.

## Optional shared GPU depth

When the Depth Camera analysis filter is immediately upstream, itself
directly targeting the parent, and the selected shader needs depth but
not CPU surface coordinates, hypershader discovers the optional
sight_depth_gpu_provider_v1 interface on tick. The producer owns the
R8 map and prepares a requested completed sequence on its video tick.
Each hypershader render holds the producer reference and a scoped lease;
it clears the shader binding and releases the lease on return, including
early exits. No persistent borrowed handle, no consumer-side texture
upload, no worker lock or upload at acquisition. Unavailable maps are
treated as absent, including cold demand before producer preparation.
Existing CPU snapshots remain the fallback for older producers, CPU
surface coordinate effects and supported non-adjacent analysis chains.
Unknown intermediate image treatments remain barriers.

Run the existing model acceptance script with SIGHT_TEST_DEPTH_LEASE=1
to require the new GPU path and verify raw GPU/CPU parity, sequence reuse,
invalid ABI/age/nested leases, cold acquire, idle reclaim, topology and
reparent recovery. Use SIGHT_TEST_DEPTH_LEGACY=1 with an older Sight
module to require the CPU fallback. Real NVIDIA GL and CUDA inference
passed, as did Mesa GL with CUDA. This moves the single required depth
upload to the producer; no net performance improvement is claimed
without matched timing or multiple compatible consumers.

## Temporal qualification

Inspired by [URTI's alignment and stability measurements](https://github.com/Skynizz/URTI/blob/main/tools/analyse/alignment.py)
(MIT, Skynizz), the independently implemented offline analyzer separates
effect strength, motion attachment and aligned residual changes. It operates
on signed RGB differences between matched bypass/reference and effect renders
in normalized display-code values. It does not reconstruct linear radiance.

Run the deterministic translation fixture, including the existing native
relighting checks:

```sh
python3 scripts/test-temporal-metrics.py
scripts/verify-sight-relight-temporal.sh
```

Requires Python 3, NumPy, Pillow, and the same libobs/OpenGL/Xvfb tooling as
the existing relight probe. No new runtime dependency. The fixture translates
a textured image and a visible depth occluder, holds, then reverses. Six
paired actual shader renders compare the same lighting with and without
contact shadow/AO; known offsets define the valid overlap. The effect must
be nonzero, have all five valid transitions and four moving follow estimates,
an aligned mean absolute change no larger than 1/255, and median follow
between 0.95 and 1.05.

For offline comparison of your own paired captures:

```sh
# Optional: use an empty directory to keep the six paired probe frames.
scripts/verify-sight-relight.sh /tmp/relight-pairs
python3 tools/temporal_metrics.py /tmp/relight-pairs --offsets /tmp/relight-pairs/offsets.json
# For other captures with unknown motion, omit --offsets.
python3 tools/temporal_metrics.py /path/to/paired-captures
```

Use consecutive, matching numbered before/after PNG or PPM files, equal
resolution, identical source frame and settings except the effect under test.
Optional offsets are absolute translations in [dy, dx] pixels, in frame order.
Otherwise windowed phase correlation estimates global translation, with a
conservative peak/ambiguity heuristic. Weak evidence yields null metrics and
reduced qualification counts, not false zero motion. Translation warps exclude
newly uncovered borders and require at least 50% overlap. Follow measures the
effect's estimated motion projected onto source motion (1 attached, 0 frozen);
the score is not clamped. Aligned change measures mean absolute RGB residual
change after source motion compensation, separately from raw change.

This is a controlled translation diagnostic, not optical flow, depth
reprojection, perceptual quality, hardware timing or a general camera-motion
benchmark. Rotations, parallax, occlusions, nonlinear color processing and
moving lights can legitimately change residuals. Pure chromatic effects with
no channel-average texture may have no measurable follow. Captures are
decoded to 8-bit RGB, so alpha and HDR are not evaluated by this tool.

Initial qualification: actual 64×48 OBS/OpenGL fixture on Mesa llvmpipe,
six frames, all five transitions qualified, mean effect strength 0.01906,
unaligned change 0.00672, aligned change 0.0, median follow 0.99945
(2026-12-03). Not a hardware throughput or live-model temporal claim.

Combined native frontend verification (2026-12-07):
`scripts/verify-program-color-obs.sh HYPERSHADER_SO AFTERMARKET_SO`
loads both actual modules in a disposable OBS profile. All six checks
passed: controls ready, real red program sample, unchanged lights before
apply, key update isolated to selected filter, reuse for fill, and black
sample applied to rim. No mock provider. X11/software GL, synthetic
color source and no neural depth. The live OBS process was untouched.
Two outstanding allocations were reported at isolated OBS shutdown;
their origin is not established. Evidence:
 /tmp/hs-program-color.4U0mZG/obs.log.

### Lighting rhythm recipes

In Play, under Lighting rhythm, select Timeline musical cues or live
audio and click Add rhythm routes. The Timeline recipe maps beat to
key intensity (+15% of the declared parameter range), chorus power
to fill (+15%) and accent to rim (+20%). The live PCM alternative
maps beat, bass and kick respectively. Live PCM requires enabled
audio and a selected source name; the existing runtime determines
whether fresh audio is actually available. Neither recipe enables
capture or changes source routing automatically.

The three bindings are added together through the existing bounded
modulation matrix. Matching existing bindings are retained; conflicting
bindings or insufficient free slots refuse the entire change. Other
routes, base intensities, shader identity and independent lights remain
unchanged. Clear or adjust each route in the ordinary matrix. Missing
or stale signals retain base intensity under the existing runtime;
existing legacy audio mapping precedence is unchanged. Timeline cues
must be authored/available; this is not automatic music transcription
or sample-accurate beat synchronization.

2026-12-07: the native panel regression failed before the new controls
existed, then passed Timeline and PCM bindings, repeated application,
base/target isolation, conflict and capacity refusal and missing audio
configuration. Existing actual PCM draw, stale-signal fallback, color,
light pads, fill shadow, looks and panel controls passed. The new test
qualifies the settings route, not actual beat-driven depth-light pixels
with a live Timeline/Sight/PCM workload. The depth shader and modulation
runtime are unchanged. Logs /tmp/hs-rhythm-red.log and
/tmp/hs-rhythm-final.log. No install or push.
