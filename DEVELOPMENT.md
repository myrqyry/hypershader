# Development Checks

For mesh-deforming face materials, see [Face Art](docs/face-art.md) for
the atlas generator, isolated pixel tests, and actual Sight integration.

For the new native OBS audio visualizer and its actual audio-to-GPU
integration test, see [Audio Visualizer](docs/audio-visualizer.md).

## Sight reflection qualification

The [effect guide](docs/sight-relighting.md) records the production
contracts, hardware evidence, historical measurements and rejected
hierarchy experiments. Run the focused native tests from the checkout
root (Linux libobs development headers, C/C++ compilers, pkg-config,
Xvfb and Python; the temporal analyzer also needs NumPy/Pillow):

```sh
python3 scripts/test-temporal-metrics.py
scripts/verify-sight-relight-temporal.sh
scripts/verify-sight-reflection-history.sh
scripts/verify-sight-reflection-budget.sh
scripts/verify-sight-reflection-budget.sh 1080p
scripts/verify-sight-reflection-termination.sh refinement native
python3 scripts/test-stage-release-source.py
```

Use `native`, `odd`, or no size argument for 320x180, 317x179,
or 1920x1080 depth at 1080p output. The termination probe requires
the historical Git objects cf44439 and 1ebf452. Without refinement,
it compares the two pinned historical variants; with refinement,
it compares the current shared shader against the termination-only
checkpoint. For actual NVIDIA GL and offline timestamp intervals,
use an available existing X display:

```sh
SIGHT_TEST_HARDWARE_GL=1 scripts/verify-sight-reflection-termination.sh native gpu-timing
SIGHT_TEST_HARDWARE_GL=1 scripts/verify-sight-reflection-termination.sh refinement native gpu-timing
```

Confirm the adapter in the log. The default route uses software GL.
GPU timestamps surround the hits technique; retrieval may block
and must not be moved into a live render-thread controller.

For real model-backed integration, use compatible Sight and
hypershader modules, their data directories, and a local Depth Anything V2
ONNX file. The effect must be within the registered hypershader data
directory. The explicit six-argument harness isolates HOME/XDG:

```sh
scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL data/shaders/root/filter.sight_relight.effect
SIGHT_TEST_CONTENT_PROVENANCE=1 scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL data/shaders/root/filter.sight_temporal_reflections.effect
```

Replace the placeholders with actual paths and use the corresponding
effect path under HYPER_DATA. Set `SIGHT_TEST_HARDWARE_GL=1` for the
six-argument hardware route. Compatible installed provider libraries
must be available; verify CUDA session and renderer separately.
The cooperating content fixture and moving-flow fixture are distinct.
The hierarchy scripts and cache-policy unit are research-only; do
not interpret those results as a shipped feature. Preserve release
asset pins when changing shared shader data. Focused tests do not
establish full-suite, other-platform or live-camera qualification.

## Verify settings wiring

Run the lightweight settings verification script:

```bash
npm run verify:settings
```

What it checks (from `src/hyper_ui.c`):

- source-of-truth settings keys and types from defaults + runtime get/set usage
- UI-bound keys from `obs_properties_add_*` calls
- failures for:
  - settings keys without UI (except explicit internal allowlist)
  - UI keys that do not exist in source-of-truth
  - type mismatches between settings usage and UI widgets

To allow internal non-UI keys, add them to `INTERNAL_KEYS_WITHOUT_UI` in `scripts/verify-settings.js`.

## Native Builder validation and AI repair

The Qt Builder now offers **Validate Native Shader (no live changes)**.
It writes the current draft to an atomic, UUID-named temporary managed revision,
loads it through an isolated **private** hypershader filter, and reports the
result returned by the **real libobs effect compiler**. It does not install a
binary, attach a filter to a scene, or update the selected OBS source. The
validation revision is deleted when the private source is released; a failed
validation attempts a separate recoverable draft snapshot.

**Apply** remains a separate explicit action for the selected active hypershader
instance. The runtime returns compile success or the actual error through
per-source private settings keyed by the exact managed revision path. The
Builder refuses to attribute unrelated or superseded async results to the
current request. If an Apply compilation fails and its rejected revision is
still selected, it restores only the prior shader selection (file, preset,
version schema); other source controls are not reset. Applied revision files
remain available independently.

On a failed compile, **Prepare AI Repair** fills the local AI prompt with
compiler diagnostics and the unmodified draft. **It does not call the model**;
review the prompt and click **Generate** separately. This generates another
recoverable draft, not an automatic Apply. Repairs depend on the installed
local model; compiler errors alone do not prove correct rendered output.

Checks:

```sh
scripts/verify-builder-compile-feedback.sh   # real private libobs invalid/valid/stale paths
scripts/verify-builder-repair-prompt.sh      # real Qt native-repair prompt contract
npm run verify:dock                         # Qt UI wiring and nonautomatic Apply/repair contract
```

The isolated tests don't constitute a normal OBS GUI/NVIDIA smoke test or a
successful run of the local Qwen model. The native shader compile status also
does not substitute for visual render/pixel validation.

## Optional external WebGL2 shader import corpus

The small third-party [llm-shader-toy](https://github.com/johnPertoft/llm-shader-toy)
collection is a useful **adversarial compatibility input**, not an installed
shader pack. Tested upstream revision `be4440b7553275f3bec0a407ac70b65fde203efb`
(MIT; no upstream GLSL is vendored here): **25 shaders**, comprising 22
numbered AI-generated examples and three demos.

To reproduce the isolated test, clone that repository outside hypershader,
check out the pinned commit, and run:

```sh
python3 scripts/test-webgl2-import-probe.py
scripts/probe-webgl2-corpus.sh /path/to/llm-shader-toy/shaders
```

Set `HYPER_CORPUS_REPORT_DIR=/path/to/reports` to retain the tab-separated
per-file result tables. The opt-in runner uses its own temporary HOME and
Xvfb/libobs instance. It never copies examples into the plugin's installed
assets, touches scenes, or runs an LLM. `scripts/probe-webgl2-import.py` is a
*test-only* best-effort conversion of WebGL2 `main`, uniforms, fragment
coordinates, simple two-argument `atan`, and native wrapper boilerplate. It
is **not a production GLSL importer**, does not support arbitrary inputs or
helper-level `gl_FragCoord`, and cannot guarantee visual semantics.

On the original pinned corpus, the actual hypershader native compiler
reported **0/25** for raw WebGL2 files (`#version 300 es` is not a native
OBS effect directive). The test-only wrapper yielded **22/25** compilations;
the other three were `gpt-created-13` (matrix/rotation syntax),
`gpt-created-18` (fragment-coordinate scope in a helper), and
`gpt-created-3` (global `const` handling). These are observed against the
local Mesa llvmpipe OpenGL backend, not cross-platform promises.

For real GPU readback on one wrapped file:

```sh
scripts/probe-webgl2-pixels.sh /path/to/wrapped/gpt-created-1.effect
```

In isolated readback, `gpt-created-1` and `gpt-created-8` compiled and
produced nonuniform, nonblack pixels distinguishable from the test input.
`gpt-created-22` **compiled but output an all-black frame** in this fixture.
The pixel probe checks compiler success and measurable pixel output, **not**
visual equivalence to WebGL, temporal behavior or real OBS GUI/NVIDIA behavior.
Do not classify 22 compiled shaders as 22 correct visual effects.

## Shipped shader regression

Run the current root, Beauty Studio, Tessera and Aurelia corpus through
the actual module and compare declared input requirements and fallback
contracts. The recursive catalog also includes separately tested
transitions and Stream Restoration; this script is not the entire library:

```sh
scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data
```

See [the per-shader audit](docs/SHIPPED-SHADER-AUDIT.md) for coverage and limitations.

### Elastic Whip distance and shader masks

```sh
python3 -B scripts/test-shader-smoothstep.py
bash scripts/verify-elastic-whip.sh /path/to/hypershader.so /path/to/data
```

The static check rejects nonascending literal smoothstep edges. The isolated
OBS OpenGL probe reads the shipped Bézier routine and compares rendered
distance samples to an independent dense curve sample, covering both
concave sides, a single-root case, and straight-line fallback.

### Native color, mesh and post-processing helpers

```sh
STDLIB_TEST_MODES="colors mesh postprocess" \
  bash scripts/verify-stdlib-loader.sh /path/to/hypershader.so /path/to/data
```

The native probes exercise Overlay, Hard Light and mixed-branch Lab,
cube and octahedron hits, nearest-instance shading under nonuniform scale,
and post-processing with bound depth and velocity channels.

For mesh shaders, place the `HS_MESH_DECLARE_TYPES` macro before any mesh
use in the pixel entry point. OBS emits nested types in first-use order
and strips array members, so the native mesh holds up to 12 triangles and
the instance set holds up to 16 named slots. The sphere helper is an
eight-face octahedron; its subdivision argument is reserved.

For post-processing, include the standard, math and noise headers first.
Use named textures rather than passing samplers as function parameters.
`HS_POSTPROCESS_COLOR`, `HS_POSTPROCESS_DEPTH`, and
`HS_POSTPROCESS_VELOCITY` select those uniforms before the header is
included; the defaults are `image`, `hs_input0`, and `hs_input1`. Enable
depth and motion stages only when their corresponding inputs are bound.
The combined pass accumulates changes relative to the original texture
and preserves the supplied base color. It is not a serial render graph;
feeding a filtered result into the next stage requires an intermediate
texture.

### Fixed full-float tables and Voronoi Assembly

```sh
python3 scripts/generate-voronoi-assembly.py --check
HS_BAKE_FIXED=1 bash scripts/verify-baked-graph.sh /path/to/hypershader.so
bash scripts/verify-voronoi-assembly.sh /path/to/hypershader.so
# Optional isolated physical-GPU timing, not a CI gate:
HS_ASSEMBLY_HARDWARE=1 bash scripts/verify-voronoi-assembly.sh /path/to/hypershader.so
bash scripts/benchmark-voronoi-assembly.sh /path/to/hypershader.so 1920 1080
bash scripts/verify-two-buffer-graph.sh /path/to/hypershader.so
bash scripts/verify-transition-graph.sh /path/to/hypershader.so
```

The generator uses only checked-in first-party inputs; edit
`scripts/voronoi-assembly.effect.in` or the generator, regenerate, then
update the pinned runtime asset blob in `scripts/release-assets.txt`.
The native correctness tests qualify the SDR libobs path, not actual
music response, HDR or other graphics backends. The optional offline
benchmark measures the isolated native draw, not live streaming FPS.
See [effect setup](docs/voronoi-assembly.md) and [graph descriptors](docs/TWO-BUFFER-GRAPH.md).

#### Native preset-switch regression

Use a matching built or staged module and data directory:

    : "${MODULE:?Set MODULE to the hypershader module binary}"
    : "${DATA:?Set DATA to its matching data directory}"

    bash scripts/verify-voronoi-switch.sh "$MODULE" "$DATA"

On a physical Linux GPU:

    HS_ASSEMBLY_HARDWARE=1 bash scripts/verify-voronoi-switch.sh "$MODULE" "$DATA"

For the actual optional upstream filter chain, provide installed module
and data paths and a local face-landmarker task:

    : "${SIGHT_MODULE:?Set the Sight module path}"
    : "${SIGHT_DATA:?Set the Sight data directory}"
    : "${EMULENS_MODULE:?Set the Emulens module path}"
    : "${EMULENS_DATA:?Set the Emulens data directory}"
    : "${FACE_MODEL:?Set the local face-landmarker task path}"

    HS_ASSEMBLY_HARDWARE=1 HS_SWITCH_FACE_MODEL="$FACE_MODEL" \
      bash scripts/verify-voronoi-switch.sh "$MODULE" "$DATA" \
      "$SIGHT_MODULE" "$SIGHT_DATA" \
      "$EMULENS_MODULE" "$EMULENS_DATA"

The probe creates an isolated profile and uses synthetic video.
It requires six successful native preset switches and, when supplied,
successful loading of the face model.

See [the incident investigation](docs/voronoi-assembly.md#december-13-shader-switch-crash-investigation)
for its evidence boundaries.

## Numerical effect qualification

Use the project-local [hypershader-numerical-effects skill](.agents/skills/hypershader-numerical-effects/SKILL.md)
for iterative solvers, generated effects, packed numerical textures and
CPU/GPU parity.

### Authoring tests

    python3 scripts/test-diffusion-curves.py
    python3 scripts/test-diffusion-harmonic.py
    QT_QPA_PLATFORM=offscreen python3 scripts/test-diffusion-curve-editor.py

Install optional dependencies from
[tools/requirements-diffusion-curves.txt](tools/requirements-diffusion-curves.txt)
in a dedicated environment. On Ubuntu, the PyQt6 editor also requires
`libegl1` and `libgl1`, including with the offscreen Qt platform.

### Native rendering tests

    : "${MODULE:?Set MODULE to the hypershader module binary}"
    : "${DATA:?Set DATA to its matching data directory}"

    bash scripts/verify-diffusion-curves.sh "$MODULE" "$DATA"

    for fixture in linear curved dense gradient random texture odd; do
      HS_PROBE_CURRENT_DISPLAY=0 bash scripts/verify-diffusion-gpu.sh "$MODULE" "$DATA" "$fixture" \
        || exit 1
    done

For the physical GPU path:

    for fixture in linear curved dense gradient random texture odd; do
      HS_PROBE_CURRENT_DISPLAY=1 bash scripts/verify-diffusion-gpu.sh "$MODULE" "$DATA" "$fixture" \
        || exit 1
    done

Do not substitute shader compilation or the Python suite for actual
native rendering. Record the module revision and graphics adapter.

### Isolated GPU measurements

    HS_PROBE_CURRENT_DISPLAY=1 HS_HARMONIC_BENCH_SIZE=1080p \
      bash scripts/verify-diffusion-gpu.sh "$MODULE" "$DATA" texture

    HS_PROBE_CURRENT_DISPLAY=1 HS_HARMONIC_BENCH_SIZE=2160p \
      bash scripts/verify-diffusion-gpu.sh "$MODULE" "$DATA" texture

Compare matching fixtures and module builds without overlapping
benchmark workloads. Record sample count, median draw time, output
geometry, solver grid, reference agreement and convergence captures.

The measurements are isolated GPU draw costs, not streaming FPS.
See [editable diffusion curves](docs/diffusion-curves.md) for the
numerical contract.

## Shader-driven input controls

The first controls after Category, External Plugins, Shader Preset and Custom File are the external
inputs requested by the successfully loaded effect. Audio, Sight and native
analysis, then numbered or named texture slots precede shader parameters and
global overrides. Unused controls are hidden. Texture slots selecting Audio
Spectrum also reveal the audio-source selector immediately.

The existing recursive metadata scanner recognizes executable native audio
and Sight identifiers and the audio_band helper, as well as explicit audio
annotations and the existing named/numbered texture contract. Shared face
and segmentation resources can use Sight or native analysis; the user's
provider selection is not changed automatically. Standard-library uniform
declarations, comments and shader-owned audio_gain parameters are not input
requests. This is conservative lexical discovery, not shader call-graph
analysis. The existing Sight channel inventory and audio opt-in remain intact.

```sh
scripts/verify-input-ui-obs.sh /path/to/hypershader.so /path/to/data
```

The isolated regression compiles real effects and switches a real filter
between different input contracts, checks actual libobs property order and
visibility, named labels, and audio-spectrum selection. It also verifies the
Face Mesh Wireframe shader's native sampler syntax. No models are required
to exercise the UI; inference quality and ordinary OBS GUI operation are
separate checks.

## Live shader catalog

The native preset/category dropdown and Shader Manager discover the current
installed shader folder, not a fixed inventory. In Qt-enabled OBS, the dock's
filesystem watcher coalesces changes and refreshes native source properties
on the UI thread, even when the dock is hidden. New files, removals, renames,
metadata edits and atomic editor saves are covered. Reopening native properties
or changing categories also rescans the folder, including in non-Qt builds.
The watcher does not choose or apply a different shader. Existing saved
relative-path preset IDs stay stable; a removed active shader is not replaced
automatically. The runtime picker intentionally offers native .effect files,
while Shader Manager can also browse its separate draft/import categories.
Preview, test and platform collections are excluded from the installed library.
The shared required-plugin bitmask is an orthogonal catalog filter,
not provider discovery or a change to role classification. A filtered-out
selected preset remains pinned; changing either filter does not apply a shader.

Run the regression against a staged build (the harness copies data into a
disposable directory and does not touch the user's OBS installation):

```sh
scripts/verify-live-shader-catalog.sh /path/to/hypershader.so /path/to/data
```

This exercises real libobs properties, update-properties signals, and the Qt
watcher/catalog on Linux. Native GUI restart and other OS backends still
require their own acceptance checks.

## Verify Shader Manager discovery

The Qt dock browses shader files in `data/shaders/` (loose),
`data/shaders/root/` (library), `data/shaders/builder-applied/` (revision
files), and the existing quarantined directories. Browsing is **not**
a statement that a shader compiles. The verified-only runtime preset picker
has a separate contract. Refresh keeps the selected shader instance and
file when they still exist.

```bash
scripts/verify-shader-manager-catalog.sh
```

This compiles the actual Qt catalog helper, tests all directory categories
in a temporary hierarchy and verifies that both source and installed shader
libraries are discoverable. It does not alter OBS state.

## Verify external-plugin navigation

    scripts/verify-shader-categories.sh
    scripts/verify-category-picker.sh /path/to/hypershader.so /path/to/data --inputs
    scripts/verify-category-picker.sh /path/to/hypershader.so /path/to/data --tessera
    HS_LIBRARY_INPUT_CATEGORY_ONLY=1 scripts/verify-library-hover-obs.sh /path/to/hypershader.so

The native probe exercises the real libobs properties for filter, source
and transition roles; the Qt probe exercises the installed catalog UI in
a disposable OBS host. The curated catalog's 193 items are partitioned
into 161 without a declared external-plugin requirement and 32 requiring
Sight or Timeline. This checks navigation and saved-path retention,
not installed provider availability or successful live inference.
The default picker probe includes legacy imported collection checks
only when those local assets are present. Do not import withheld assets
just to satisfy a historical fixture.

## ONNX Runtime MediaPipe Build

When `USE_ONNX_RUNTIME=ON` is enabled with valid `-DONNXRUNTIME_INCLUDE` and
`-DONNXRUNTIME_LIB` paths, the plugin compiles with `USE_ONNX_MEDIAPIPE`
defined, linking against libonnxruntime for real MediaPipe inference.

Deploy the ONNX Runtime shared libraries **matching the version and ABI linked
by the module**; do not hard-code `libonnxruntime.so.1.17.1` for every build.
For an explicit absolute `ONNXRUNTIME_LIB` path, the CMake install rules
collect `libonnxruntime.so*` and any `libonnxruntime_providers_*.so` files
from that library's directory. Package-discovered dependencies may require
separate runtime staging. Set `-DCMAKE_INSTALL_RPATH=\$ORIGIN` in a shell
command for a local bundled runtime, then inspect the installed module's
`RUNPATH`/`RPATH` and dependencies (for example, `readelf -d` and `ldd` on
Linux). Build-time success alone does not establish deploy-time loading.
See README.md for the local install steps.


## JKPS gesture modulation

The Shader Performance panel's Gesture · X and Gesture · Y drivers use
a regular JKPS Overlay selected by UUID. Enable that source's gesture
panel and explicitly share playback, then record and complete a loop.
The existing data worker polls the optional source-local
`jkps_gesture_read_v1` procedure at a 16 ms interval (plus query time),
validates finite normalized values and publishes a cached scalar.
Rendering uses the same nonblocking cached modulation path as other
drivers; it does not query the producer on the render thread. Values
map the 0..1 coordinate onto the declared shader parameter min..max;
the base setting is never rewritten. Up to eight routes per instance
share one bounded worker, with duplicate requests deduplicated and both
axes retrieved in the same source-local proc call. A render-owned cache
snapshot is reused across graph passes. The fixed 250 ms freshness
deadline bounds a missed/stalled poll; missing, recording, hidden,
unshared or removed providers fall back to the ordinary saved parameter.
Old JKPS builds without the procedure are harmless. No hard plugin
dependency, live capture sharing, or persistent motion data.

```sh
scripts/verify-gesture-binding.sh /path/to/hypershader.so /path/to/data /path/to/jkps-overlay.so /path/to/jkps/data
```

The native test uses the actual Qt controls, isolated X11 input, both
real OBS modules and GPU readback. The URL Source driver retains its
own polling cadence, scalar semantics and freshness configuration.
Physical tablet capture and live gameplay/frame-time performance are
not established by the isolated test.


## Modulation matrix regression

Legacy single-route scene settings remain the primary row. Additional rows
are stored in a bounded array with their own exact shader-path identity;
switching shaders cannot activate an old extra row. Duplicate parameter
routes update the existing row; a ninth distinct route is rejected.
Removing the primary promotes the next row. Invalid/missing external
samples fall back independently. A legacy client setting the primary
driver Off disables all rows; an explicit UI clear removes the selected
row, including obsolete uniform names. The matrix remains per instance
and uses one driver per bounded float, not an additive multi-driver sum.

The updated gesture binding probe checks three real pixel channels at
once, same-axis fan-out, mixed oscillator/gesture routes, independent
clearing, primary promotion, opt-out and recovery. The worker unit checks
mixed URL/gesture requests, stale channels and configuration changes.

## Optional Soma generation

The native Shader Builder can use an explicitly shared authenticated local
model in Soma via its versioned soma_inference_v1 API. Generate with Soma
submits the existing shader authoring prompt, polls the ticket, and returns
a recoverable draft. The local Qwen option remains separate. No dependency
on Soma at build/load time, no silent fallback, no automatic Apply.
Cancel, unavailable or revoked requests preserve the existing editor draft.

Optional verification (matching local OBS SDK, Qt6):
```sh
g++ -std=c++17 -fPIC -I/usr/local/include/obs scripts/verify-soma-client.cpp \
    $(pkg-config --cflags --libs Qt6Core) -L/usr/local/lib -lobs -o /tmp/hyper-soma-client-test
/tmp/hyper-soma-client-test
scripts/verify-soma-host.sh SOMA_MODULE SOMA_DATA HYPERSHADER_MODULE
```
The desktop probe loads both real modules in a disposable OBS 32.2
profile with isolated network/display and a deterministic loopback HTTP
fixture. It checks disabled refusal, draft delivery, private compiler
success, revocation and shutdown; it does not prove real model shader
quality or visual correctness. The fixture does not alter live scenes.

## Synapse scoped GPU input for graph filters

A graph filter immediately adjacent to a cooperating opaque SDR input
can copy the completed native-size RGBA texture into its existing
budgeted feedback input target through Synapse's scoped visitor. No
extra GPU allocation, borrowed pointer retention, CPU staging, mapping,
or source draw in the visitor. Graph execution happens after the
callback using the owned input; existing graph budget, history and
composition remain unchanged. Discovery is cached by weak source
identity, with a strong reference through the callback. Missing,
malformed, non-SDR or nonadjacent providers retain ordinary capture.
A certified exact-revision content path takes precedence; a publication
sequence is not a content certificate. This only optimizes adjacent
graph filters, not independent live channels, single-pass filters or
transitions.

Verification:
```sh
bash scripts/verify-two-buffer-graph.sh /path/to/hypershader.so "$PWD/data"
```

All 12 graph cases passed, including the new native fixture:
RED old module zero accepted visits, correct ordinary rendering;
GREEN 39 accepted visits, byte-exact asymmetric RGB graph output,
at most two ordinary warmup draws, unavailable/malformed fallback,
intermediate filter respected, direct recovery. The build's optional
MediaPipe backend was unavailable; no inference claims.

AppBridge private physical RTX 2070 SUPER test loads this actual module,
production FrameCapture and actual traced capture provider. Green source
becomes red through the real graph, then returns to green after removal.
146 accepted graph-input visits, 47/48 red snapshots, 12 direct visits
after removal, 11/12 green snapshots. 984 publications, six input drops,
zero rejects, 8/8 A/V markers before attaching the graph. Both exits 0.
See AppBridge build/display-timing-0.K8XXJW and its
adapters/linux-display/qualify_gpu_hyper.sh. The GPU copy eliminates
source draw work, not all texture copies, and no performance or
real-gameplay claim is established. No installation or push.

### Cross-project shader translation probe

The existing CrossTL/Naga experiment at `../.experiments/naga-crosstl-probe`
provides a build-time OBS effect adapter for Szion's Adaptive Sharpen ABI.
With that experiment's pinned Python/Node environment installed, run:

```sh
bash scripts/verify-crosstl-sharpen.sh
HS_PROBE_CURRENT_DISPLAY=1 bash scripts/verify-crosstl-sharpen.sh
```

The first command uses isolated Xvfb; the second uses a separate libobs
process on the current X11 GPU display, never capturing the desktop.
Both load the installed hypershader module by default, or take matching
module/data paths as arguments. Override CROSSTL_BRIDGE_ROOT and
SZION_SHARPEN_SOURCE to select other checkouts. The runner prints input,
generated effect and tested module hashes and checks all pixels against
an independent CPU reference. It does not install or retain the generated
artifact. No general shader-import or full catalog qualification is
implied. See the compiler experiment README for explicit .effect generation.

For direct WGSL effects with reviewed identity-encoded scalar uniforms,
`bash scripts/verify-szion-manifest-effects.sh` exports the actual Szion
registry descriptors and compiles them through Naga and the shared
manifest adapter. The isolated filter verifies Posterize (levels 6/2/16/32)
and Color Adjust (neutral and two combined settings) against independent
CPU references. Use HS_PROBE_CURRENT_DISPLAY=1 for the GPU-backed X11
session. This is opaque SDR RGBA qualification, not proof of external
video color conversions, alpha blending, or other shader layouts.

### Embedding the native runtime in another libobs application

Configure with ENABLE_QT=OFF and ENABLE_FRONTEND_API=OFF against the
embedding application's exact libobs SDK. This existing build mode now
exports hypershader_headless_abi() returning 1; Qt/frontend-enabled
builds do not export that marker. Broadcast UI explicitly checks the
marker and OBS module version before initialization. Use a separately
provisioned data directory; no OBS Studio installation is required.
This is the same filter/source/transition implementation, not a forked
rendering engine. The host is responsible for restricting its exposed
shader settings and for verifying actual native render results.

### JSON, vocabulary and audio audit regressions

The small native JSON parser accepts one complete document (maximum
nesting depth 128), with identical count-only and token-emitting
grammar, raw string offsets and direct-child counts. It rejects
malformed separators, incomplete containers and insufficient token
capacity. Initialize the parser for each pass.

The optional local tokenizer still implements a simplified greedy
encoder over a vocabulary object, not a complete SentencePiece/BPE
implementation. Loading validates the vocabulary scope and integer IDs
before accepting a model; unsupported vocabulary layouts fail rather
than silently creating an empty tokenizer. Raw escaped token text and
full model-specific tokenization remain outside this qualification.
The greedy encoder does not normalize whitespace or perform BPE merges;
unmatched input bytes are skipped. It is not a qualified Gemma or
SentencePiece tokenizer.

On Linux with libobs development headers and a built module:

```bash
bash scripts/verify-audit-regressions.sh /path/to/hypershader.so
HS_AUDIT_UBSAN=1 bash scripts/verify-audit-regressions.sh /path/to/hypershader.so
```

The isolated tests exercise the parser in both parent-link modes,
vocabulary encode/decode and allocation balance on failed loads,
the real no-audio-output probe and repeated thread joining, FFT
normalization with/without smoothing storage, and the type-level OBS
Reset Shader Timer button. The legacy ShaderToy import and mix-probe
callbacks are not currently registered as property controls; these
tests do not imply a restored import UI or a qualified LiteRT model.

### First-use native dock regression

Run `bash scripts/verify-cold-start-dock.sh /path/to/hypershader.so`
against a built Qt module on Linux with OBS, Qt6 development headers,
Xvfb and Node on PATH. The isolated profile verifies empty and sole
target states, retained selection, role mismatch explanations, shader
error and recovery properties (including UI-thread notifications for an
unattached, non-rendering filter), conditional audio diagnostics, actual
native validation failure and visible repair prompt, writable Save As
export, and missing/restored compiler prerequisites. It does not
install into the user's OBS profile. Save As is an export, not an
automatic registration of unvalidated code as an executable preset.
Play interaction and variation locks are exercised by
`scripts/verify-performance-panel.sh`, including external updates
during slider drags, focused numeric edits and open combo popups,
and same-instance focus restoration after an Enter commit.
`scripts/verify-library-hover-obs.sh` checks the actual preview pixels,
six-second cutoff message, replay, cleanup and live-target isolation
on X11. Unsupported preview backend guidance is capability-gated;
actual Wayland/macOS/Windows behavior remains unqualified.

The native optional-dock test (`scripts/verify-optional-dock-obs.sh`)
checks the actual 360-pixel floating dock width in Builder and Pipeline,
with fully contained, labelled actions. Two-row action layouts avoid
forcing the entire tab widget wider. This is Linux/X11 Qt geometry
qualification, not a guarantee for every theme, scaling factor or OS.

### Restoration qualification

With a freshly built compatible module and staged or checkout data, run:

    bash scripts/verify-stream-restoration.sh MODULE DATA
    HS_TEST_PRESSURE=1 bash scripts/verify-stream-restoration.sh MODULE DATA

The optional pressure test starts a raw video consumer and deliberately
delays a synthetic fixture's render callback to exercise the real OBS
average-frame-time budget. It verifies Auto cap/recovery, manual High,
and disabled-effect receipt expiration with patch denoise enabled.
For offscreen native NVIDIA qualification, use an existing suitable
X display and add HS_TEST_HARDWARE_GL=1. Confirm the adapter line; the
default uses Xvfb/Mesa software rendering. These tests do not capture
the desktop, open user scenes, or benchmark production GPU throughput.

For an isolated hardware shader-cost comparison of Economy, High with
Patch denoise, and High with Non-local means, use:

    bash scripts/benchmark-restoration.sh

Requires an existing suitable hardware X display; confirm the adapter
line. Reuses an opaque synthetic SDR input and render target, warms each
mode four times, rotates draw order and reports 12 GPU timer samples
per mode at 720p and 1080p. Excludes upload, readback, OBS scene
composition and other plugins. No live profile or desktop capture.
On the RTX 2070 SUPER the 2026-12-13 medians were:

| Resolution | Economy | High + patch | High + NLM |
| --- | ---: | ---: | ---: |
| 1280 x 720 | 0.0451 ms | 0.1270 ms | 0.8997 ms |
| 1920 x 1080 | 0.0944 ms | 0.2765 ms | 1.9965 ms |

These are isolated shader timings, not a guarantee of live frame rate
or a matched marginal-cost comparison (Economy omits band smoothing).

### Offline native-capture review room

Compare existing filter, source and transition audits without launching OBS,
rerendering effects or copying capture media. Each archive must contain its
native audit results and provenance JSON; review notes are optional.

    python3 scripts/generate-shader-review-room.py \
      --audit filter=/path/to/filter-audit \
      --audit source=/path/to/source-audit \
      --audit transition=/path/to/transition-audit \
      --output /path/to/private/review-room.html

Open the generated HTML locally. Keep it and its referenced media private.
Use `--refresh` to regenerate a previously generated report. The report
compares captured and current effect-file hashes. When captured bytes are
recoverable from local Git history, it separates comment-only edits from code
changes; otherwise a byte mismatch remains conservatively code-changed.
Comment-only applies only to that effect file: it does not verify transitive
includes, module binaries, input settings, or live rendered pixels. Export
comparison notes as JSON for follow-up; review code-changed entries against
their required inputs before recapturing them.

    python3 scripts/test-shader-review-room.py
    PLAYWRIGHT_ENTRY=/path/to/playwright/index.mjs \
      node scripts/test-shader-review-room-browser.mjs /path/to/private/review-room.html

The browser test uses an existing Chromium installation (override with
`BROWSER_BIN`) and a generated report containing at least two captures,
including two animated captures. It checks real media decoding and offline
interaction, not shader rendering.

## projectM integration qualification

The [Milkdrop integration decision](docs/projectm-integration.md)
documents upstream licensing and renderer ownership, the integrated Linux
source boundary, and the reproducible Linux proof. The standalone
`scripts/verify-projectm-bridge.sh` executable qualifies actual projectM
4.1.8 rendering and real OBS texture draws without changing or installing
the production plugin. The standalone proof does not modify the production module. The integrated mode has its own isolated libobs test, `scripts/verify-milkdrop-source.sh`. CMake automatically builds the pinned and texture-bounded projectM source on Linux.

The public preset catalog uses the existing libcurl transport. Run `scripts/test-milkdrop-catalog.sh` for deterministic path, index, blob, cache and offline tests, and the live catalog integration workflow described in the Milkdrop integration document for the actual upstream/OBS path.
