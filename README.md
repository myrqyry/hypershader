# hypershader

**A native shader and visual-effects framework for OBS Studio.**

hypershader is a native OBS shader runtime for creating reusable filters,
procedural sources, audio visualizers and transitions. Effects can use typed
controls, GPU feedback, live audio, source textures and shared computer-vision
signals without needing to start their own inference pipeline.

Unlike a general-purpose single-shader host such as
[OBS Shaderfilter](https://github.com/exeldro/obs-shaderfilter), hypershader
focuses on reusable runtime facilities and multi-stage effects. Shadertoy,
ISF, ReShade and shaderfilter-style formats are optional authoring or
porting paths, not the underlying runtime architecture.

[Included presets](data/shaders/README.md) ·
[Shader authoring](data/shaders/SHADERS.md) ·
[Build and install](#build-and-install) ·
[Sight integration](#reusing-live-latent-lab-sight-signals)

> **Development status:** Linux is the main real-renderer verification
> target, including Mesa and NVIDIA OpenGL for Sight reflections. The cited
> Windows/macOS build-package matrix passed; interactive rendering remains unqualified. The public source distribution retains a
> reviewed native preset collection; see [unreleased changes](CHANGELOG.md).

Optional **Timeline musical clock** support lets compatible shaders follow a
shared playhead/BPM and beat/bar phase, with local audio timing as the fallback.
See the [audio visualizer guide](docs/audio-visualizer.md). Sight depth/matte
consumers can select shared GPU or private CPU map transport; the matched
two-effect experiment reduced private uploads but did not demonstrate faster
frame time ([qualification](docs/sight-matte-contract.md)).

## Original instruments

| Brass Register | Paper Tide | Spectral Garden |
| :---: | :---: | :---: |
| ![Brass Register GPU preview](data/shaders/root/previews/source.brass_register-49728ce30eb6b656.png) | ![Paper Tide GPU preview](data/shaders/root/previews/source.paper_tide-f7e6f0aad1ba92a4.png) | ![Spectral Garden GPU preview](data/shaders/root/previews/source.spectral_garden-dad94309c6ccee3e.png) |
| Audio-reactive source | Audio-reactive source | Audio-reactive source |

| Topographic Etching | Contact Filaments | Afterimage Press |
| :---: | :---: | :---: |
| ![Topographic Etching GPU preview](data/shaders/root/previews/filter.topographic_etch-13f00946109ffc35.png) | ![Contact Filaments GPU preview](data/shaders/root/previews/filter.contact_filaments-87f35cd422c04f1d.png) | ![Afterimage Press GPU preview](data/shaders/root/previews/filter.afterimage_press-f330550012982865.png) |
| Sight depth filter | Sight hand-tracking filter | GPU feedback filter |

*Existing libobs/OpenGL fixture renders, not new live-camera captures.*
[Instrument setup and render verification](docs/original-instruments.md).

[Install locally](#build-and-install) · [Build checks](https://github.com/myrqyry/hypershader/actions) · [Distribution scope](docs/INITIAL-SNAPSHOT.md)

## What it can do

### Native OBS effect types

hypershader registers three OBS-facing effect types:

- **hypershader Filter** — apply shaders to an existing source.
- **hypershader Source** — render procedural graphics, audio visualizers, and reactive sprites directly.
- **hypershader Transition** — render shader-driven A/B scene transitions with native transition progress and audio mixing.

The same authoring model and most host controls are shared across those lanes.
The [TransitionFX-inspired collection](docs/transitionfx.md) provides 33 native A/B scene effects with adjustable strength and timing. The [VFX Lab collection](docs/VFX-LAB.md) adds nine independently authored transitions: Rift Portal, Hyperspace, Ember Erosion, Contour Scanner, Prism Fracture, Spatial Gallery, Ember Disintegration, Organic Dissolve and Voronoi Assembly. Prism Fracture offers optional solid 3D shards, directed impulses, turbulence and floor rebound with deterministic scrubbing. Organic Dissolve evolves a chemical reveal field; Ember Disintegration uses [persistent transition graphs](docs/TRANSITION-GRAPHS.md) to capture outgoing scene colors at particle birth. The [Temporal Ghosts filter](docs/TEMPORAL-GHOSTS.md) adds four genuine time-spaced afterimages.

**Qualification:** earlier Linux software OpenGL runs covered 51 root shaders, 33 TransitionFX presets, six stateless VFX Lab presets, the stateful disintegration probe, and 34 native Studio integration checks. The transition graph probe also passed with the headless build. These are historical test counts, not a current full-catalog pass. The newer Sight reflection probes also passed on NVIDIA OpenGL; HDR transition graphs and other platforms remain unqualified.

[Texture Workbench](tools/TEXTURE_WORKBENCH.md) adds local texture packing, unpacking, material-layout conversion and a native four-input Texture Channel Pack source. The offline tool is standalone and optional; OBS does not need Python to render the live shader.

### Astral Optics

Three procedural sources (**Gimbal**, **Heart**, **Helix**) and three
live-video filters (**Swarm**, **Glass**, **Orbit**) use native single-pass
optics with adjustable quality, motion, color and geometry controls.
They require neither an external plugin nor texture inputs. The six
digest-matched preview stills are native renderer captures; see
[Astral Optics controls and recipes](docs/astral-optics.md).

### Book of Shapes

Three archival plotter-style procedural sources (**Gravity Well Plotter Lattice**,
**Quarter-Arc Truchet Weave**, **Bell-Envelope Pulsar Ridges**) and three
signal-driven live-video filters (**Anisotropic Hatch Cell Plotter**,
**Lens Grid & Cell Shift Reframer**, **Flow-Line Vector Engraving**) run as
native single-pass effects with no external plugins or texture inputs; see
[Book of Shapes controls and recipes](docs/book-of-shapes.md).

### Cloud Lab

Three volumetric atmospheric sources (**Tomographic Section Z**,
**Mesocyclone Standing Wave**, **Radiance Transmittance Ledger**) and three
signal-driven live-video filters (**Crepuscular Sun-Gate Shafts**,
**Anisotropic Shear & Erosion Drift**, **Iso-Density Section Z Scanner**) run
as native single-pass effects with no external plugins or texture inputs; see
[Cloud Lab controls and recipes](docs/cloud-lab.md).

### Material Studies

Three procedural material sources (**Capillary Wave Pool**,
**Crazed Celadon & Kintsugi**, **Banded Agate Geode**) and three tactile
live-video surface filters (**Chipped Enamel & V-Engraving**,
**Capillary Meniscus Refraction**, **Woven Textile Micro-Fibre**) run as
native single-pass effects with no external plugins or texture inputs; see
[Material Studies controls and recipes](docs/material-studies.md).

### BX3D Codec

Three 8-bit 3D tile-codec sources (**Universal Gradient Codebook**,
**Breathing Earth Torchlit Codec**, **Sixteen-Scale Sprite Occluder**) and
three signal-driven live-video filters (**MMC5 Gradient Tile Codec**,
**32-View Quantized Parallax Relief**, **Cinepak Vector-Tile Codec**) run as
native single-pass effects with no external plugins or texture inputs; see
[BX3D Codec controls and recipes](docs/bx3d-codec.md).

### BX Video 1

Three NES PPU/ROM-architecture sources (**Universal Gradient Atlas**,
**Cartridge Bank Strata**, **Breathing Earth Topograph**) and three
signal-driven live-video filters (**BX Video 1 Gradient Codec**,
**MMC5 ExGrafix Attribute Lensing**, **DPCM Delta-Modulated Stream**) run as
native single-pass effects with no external plugins or texture inputs; see
[BX Video 1 controls and recipes](docs/bx-video-1.md).

### Christmas Simulator 3D

Three diorama sources (**Trackside Telemetry & Orbital Loop**,
**Catadioptric Bauble Diorama**, **Six-Biome Parallax Snowglobe**) and three
live-video filters (**Incandescent Bauble Halation**,
**Diorama Tilt-Shift & Cab Drag**, **Frosted Windowpane Thermal Melt**) run
as native single-pass effects with no external plugins or texture inputs; see
[Christmas Simulator 3D controls and recipes](docs/christmas-simulator-3d.md).

### Optical lens controls

Choose **Optical Halation** for highlight-conditioned warm diffusion
and 4-, 6- or 8-ray diffraction with adjustable length and rotation.
The **Lookdev - Exponential Splat Bokeh Field** source provides
circular or faceted apertures, exponential focus falloff, glass
catchlights and deterministic time-sampled optical splats. Incandescent
Bauble Halation uses a stationary aperture sampling pattern to avoid
flicker on stationary input. The effects are native, require no textures
or external plugins, and expose their optics in shader-generated controls.
See [Optical Halation](data/shaders/OPTICAL_HALATION.md) and
[Lookdev](docs/lookdev.md) for setup and validation.

### Beauty Studio

The **Beauty Studio** collection contains ten native webcam filters:
[Porcelain, Complexion, Rosewater, Soft Focus, Lip Glaze, Lashline, Bright Eyes, Dewdrop, Studio Light and Face Sculpt](docs/beauty-studio.md).
All except Soft Focus use the existing face geometry.
All provide an adjustable strength and a zero-strength bypass.

### Face Art

[Face Paint](docs/face-art.md) maps procedural designs and custom PNG textures
onto the deforming tracked face mesh, with a reusable UV authoring guide.
[Face Accessories](docs/face-art.md#face-accessories) adds procedural 3D glasses,
horns, halo, hat and animated sparks, projected PNG stickers and mouth-open
activation. Use the existing Face Mesh or Sight face channel; no additional model is needed.

### Native MediaPipe face surface

When the ONNX **Face Mesh** graph is enabled for a filter, hypershader
can expose 468 face landmarks through hs_landmarks. Effects can now also
request hs_face_surface (256×256 RGBA32F GPU triangle coverage) and
hs_face_triangles (898×1 RGBA32F triangle-to-landmark IDs). The surface
stores a normalized triangle ID in R, the first two barycentric weights
in G/B, and coverage in A; the third weight is 1-G-B. The surface
clears on face loss and hs_face_present remains the authoritative gate
for effects to skip face overlays.

The opt-in **Face Mesh Wireframe** filter demonstrates this without adding a
second inference engine. The existing face detector/model path is unchanged.
Shadertastic's face topology is credited in the source header; the
rasterization code is independent and native to hypershader. This is
**face geometry**, not true selfie/person segmentation, and does not make
hand, pose, or depth graphs operational.

Face-surface geometry is cached per filter instance. Exact normalized
X/Y coordinates and validity determine whether the existing raster is
reusable; Z and changes between finite positive visibility values do
not affect this map. A changed valid geometry redraws normally. Face
loss clears once, and repeated empty results reuse that clear surface.
Nonfinite visibility is invalid. This optimization does not skip
inference, change tracking precision, or introduce a second GPU
backend.

Standalone real-OpenGL verification: bash scripts/verify-face-surface-obs.sh.
The December 3 allocation/state-reuse probe verifies 121 equivalent
updates without additional vertex flushes or raster passes, byte-exact
full-surface reuse and restoration, actual movement, loss, invalid
visibility and reacquisition. Face-region native pixel and native
boundary checks also passed. These are deterministic work-reduction
checks on Linux software OpenGL, not physical GPU timing benchmarks.
The separate historical Fun Face fixture currently cannot load its
missing data/shaders/root/fun_face.effect asset; no pass is claimed
for that test or for a new whole-module build.
The end-to-end ONNX → OBS → surface shader check uses a separate public
256×256 RGBA face fixture with scripts/verify-mediapipe-filter-obs.sh
and data/shaders/tests/mediapipe_face_surface_probe.effect. No face
photographs are committed to this repository.

### Native tracking capture backpressure

The native MediaPipe path now checks its single inference slot before
GPU scaling, staging or mapping. A busy or contended worker skips that
capture entirely; it does not enqueue additional frames or wait for
the worker. Submission rechecks the slot and mapped row pitch. The
read-only OBS procedure `hypershader_mp_capture_stats_v1` exposes
`busy_skips`, `staged` and `submitted` counters.

December 3 Linux native ONNX/OBS qualification used existing local
face models and a public face fixture: 194 busy skips, 297 staging
requests and 297 submitted frames in the final burst regression. The face landmark probe read
0.4980 and returned to zero on blank input. Native boundary and face
surface regressions passed. The ONNX-only build guard was repaired
separately (ba29dde); LiteRT was not enabled or tested. These counters
measure avoided GPU work, not frame-time or throughput gains. The
native test accepts an isolated module data directory via
`HS_MP_TEST_DATA` with the shader inside that directory. No new model assets or mandatory runtime dependencies are included.
Aftermarket reads these optional counters in its Plugin diagnostics
dashboard; the combined production OBS test verified actual ONNX
submissions and counter changes. Owned texture memory accounting for
hypershader is not implemented by this checkpoint.

### Shader runtime

[Native entity texture reuse](docs/entity-texture.md) avoids redundant RGBA32F scene uploads while retaining exact records, hidden slots and shader-reload binding.

- **Metadata-driven controls** from comments beside shader uniforms.
- **Conditional controls** with native `@show_if` expressions tied to other shader uniforms.
- **Global animation speed**, timer reset, opacity and blend controls.
- **Mouse input**, resolution/time/frame uniforms, and OBS source dimensions.
- **Four optional texture channels** backed by images, OBS sources, or audio spectrum data where supported. Local image decoding runs asynchronously and retains the last valid texture during replacement. Explicit single-level BC1/BC3 DDS image channels can be selected using a `.bc1.dds` or `.bc3.dds` file; see [compressed image channels](docs/compressed-image-channels.md). Identical compressed assets share native residency across instances with a bounded payload budget.
- **Audio reactivity** with bass, mid, treble, and level bindings.
- **Previous-frame feedback** through `hs_history`.
- **Named texture inputs** with semantic names, custom labels and optional resolution/time uniforms, backed by the existing four input slots.
- **Live source textures** from already-showing OBS sources and independent scenes, with real capture dimensions.
- **Native persistent render graphs** with up to eight named ordered passes, independent history, configurable resolution, optional RGBA16F or named-filter RGBA32F data storage, fixed-size data targets and bounded per-instance allocations.
- **Source compositing** and host-level blend modes without forcing every shader to reimplement them.
- **Typed controls** for scalar, boolean, vector, and enumerated shader parameters.
- **Readable shader names and categories** while preserving stored paths and scene compatibility.

### Milkdrop visualization (Linux)

Choose **Renderer → Milkdrop / projectM** on a hypershader Source.
Use three original audio-reactive presets or a trusted local texture-free
`.milk` file, the existing audio source / OBS mix selector, render rate,
internal render scale, timed/beat cycling and transitions. The renderer owns an independent
bounded OpenGL worker; OBS draws its latest completed frame, with no
separately started service. Load the public [Cream of the Crop](https://github.com/projectM-visualizer/presets-cream-of-the-crop) catalog, search by title, author or category, download individual presets into the normal dropdown by title and author. Downloaded presets participate in timed/beat cycling alongside the built-ins; custom local files remain a single selection. No preset pack is bundled. Switch back to Native Shader without losing
the saved shader. The renderer is opaque SDR, up to 1080p internal
resolution; external image dependencies and `.milk2` are not supported.
The X11/XWayland Linux backend is qualified; Windows/macOS remain native
shader only. See [Milkdrop integration](docs/projectm-integration.md)
for operation, validation and platform details.

### Live audio and FFT

The existing native OBS audio engine drives eight measured bands, live PCM
and FFT textures. Optional kick/snare-region energy, spectral flux,
approximate tempo, beat phase, bar phase and confidence signals reuse the
same worker. Drum-region names do not imply isolated instruments. The
The ordinary Source includes spectrum orbit, phosphor oscilloscope and
spectral history strata. See [audio visualizer](docs/audio-visualizer.md).

### Original Instruments — first-party shader collection

Six native effects use the real hypershader signal pipeline rather
than additional third-party ports: **Brass Register**, **Paper Tide** and **Spectral Garden**
(audio-driven sources), **Topographic Etching** (Sight depth), **Contact
Filaments** (Sight hands), and **Afterimage Press** (previous GPU output).
The audio, depth, pinch and temporal controls drive real shader uniforms.
See [Original Instruments](docs/original-instruments.md) for setup,
captured previews and verification boundaries.

### Pattern Studio

Three independent color-keyed material slots with soft mattes, RGB/YCbCr/HSV
matching, procedural or live patterns, alpha-preserving blending, shading and
aspect-aware animation. The opt-in **Pattern Studio: Living** variant adds independent persistent reaction-diffusion materials to all three slots. See [Pattern Studio](docs/pattern-studio.md).

### Living Field

Five persistent organic materials based on three reaction-diffusion equations,
with optional audio and source excitation, adjustable palettes and surface
relief. Optional Sight matte, relative depth and linked flow can excite
or transport the chemical state; subject/background clipping is independent.
See [Living Field](docs/living-field.md).

### Voronoi Assembly

An original finite radial mosaic of 48 beveled convex prisms, with a
cached full-float geometry pass, compact poses, separate conservative
primary/shadow bins, manual or musical/time motion, four materials
(including live source), adjustable geometry and lighting, and optional
four-sample antialiasing, perspective orbit, optional GGX lighting,
inter-shard and five-tap soft shadows, receiver acceleration, bounded
ambient occlusion, deterministic impact/settle motion and optional
prefiltered studio/panorama environment lighting. The alternate Streaming
mosaic mode repeats a seamless 48-cell periodic topology with bidirectional
travel and bounded GPU storage. See [Voronoi Assembly](docs/voronoi-assembly.md).

### Shader library and standard library

The standard library in `data/stdlib/`, native runtime effects, test fixtures,
and a conservative selection of independently authored presets remain tracked.
Imported collections, reference-based presets, and unresolved model binaries are not part of this repository. The original development repository and its history remain separate.

Retained presets include the Sight-reactive effects, native audio visualizers,
Ink Currents, Ripple Glass, Vidicon Afterglow, Optical Halation, P-Frame Drift,
Warp Tape, and independently implemented procedural sources. Existing credits
and technical references within retained shaders are preserved.

The native Library tab retains digest-matched still images and
previews installed native Source and Filter effects on hover. After a short
dwell, one private 320 × 180 preview renders with default parameters; filters
use a neutral gray sample, not your scene. It stops on pointer exit, category or
external-plugin filter changes, search,
tab/dock hide, six seconds of preview activity or broadcast render pressure.
No automatic Apply, audio capture, tracking or native model startup. Native
display support currently follows the Graph preview (X11 on Linux and the
Windows backend); other platforms retain the still previews. Transitions,
quarantined files and editor drafts do not start on hover. See
[Library preview verification](docs/library-hover-preview.md).

See [included presets and review status](data/shaders/README.md). Tests or
historical documentation involving excluded effects may require the local
review collection. Do not publish packages from a checkout containing
unreviewed local assets.

## Effect hotkeys

Every hypershader filter instance has **Enable effect** and **Disable
effect** actions in OBS Settings > Hotkeys, under its own filter name.
Bind both actions to the same key for a toggle (or assign separate keys).
No binding is assigned by default. OBS saves the bindings with the filter,
and changing the shader preset or renaming the filter does not replace them.
This controls the entire filter, not individual shader parameters.

Verified against actual libobs registration, routed callbacks, repeat
press/release, independent instances, saved bindings, reloading and removal
using `scripts/verify-effect-hotkeys.sh`. Reference: Spectrum's
[source hooks](https://github.com/Voidscape-Development/Spectrum/blob/8af962d220c23e7ee3bf1bd78808887203a85950/src/common/source-hooks.c);
this implementation uses our existing instance lifecycle directly.

## Play dock

The hypershader dock has a shared target-instance selector and three core tabs:
**Play**, **Library**, and **Builder**. Play builds its controls from the
selected instance's compiled native OBS property schema. It provides
requested audio/Sight/texture bindings, the shader's own typed controls,
global compositing/time controls, bypass, freeze, and live input activity.

A new dock explains how to add an instance and automatically selects the
sole available target. Library explains role mismatches and unavailable
loads. Builder provides native compiler diagnostics, a visible repair
action for the failed draft, and **Save As** into a writable user export
folder (not automatic preset registration). Failed shader loads display
an error in OBS properties and refresh even on inactive instances.
Play preserves active edits, dropdowns and slider drags during polling
and restores focus after a same-instance edit commit.
Optional Graph and Pipeline tabs explain missing Node.js and provide
a Retry action without discarding the draft.

Use **Vary** to perturb bounded artist float controls by a percentage of
their declared range. Individual locks protect controls from variations.
Capture **A** and **B** to interpolate shared float controls without changing
routing, shader identity, or discrete modes. Undo restores the preceding
variation/morph values. These working looks and locks are session-local.

The **Modulation matrix** supports up to eight bounded float controls per
instance, each with an oscillator, custom formula, audio level/bass/kick/beat,
Sight motion, hand pinch, optional Data Source value, shared JKPS gesture
X/Y or authored Timeline music driver. Select a parameter and Bind/Update route; Clear route affects
only the selected parameter. The same gesture axis can drive several
controls, and both axes can be mapped at once.
The runtime evaluates the modulation at draw time, never overwriting the
stored base value. Missing/stale signals return to the base value; mappings
are tied to the exact shader selection. Audio/Sight capture remains opt-in.
Choose **Custom formula** to enter a periodic expression such as
`sin(2*pi*p)^3`. A source-owned worker prepares the curve; invalid or
pending formulas keep the saved slider value. See the [Performance dock
guide](docs/performance-dock.md#custom-formula-driver).

For Data Source, enable **Share parsed data with OBS plugins** on a compatible
URL Source provider, select a numeric/boolean JSON Pointer result, then use
**Play → Modulation → Data Source · value**. Choose the source by name
(the saved binding uses its UUID), the parameter and maximum age. The value
directly drives the bounded float, without changing its saved slider.
No extra network request is made by hypershader.

Library can load a compatible installed native effect directly on the
selected instance, retaining its original include paths and checking
native compiler feedback. Builder remains the separate authoring workflow.
See [Play dock verification](docs/performance-dock.md).

### Shader property and texture-input refinements

Reactive Sprite's filter and source hide temporal dynamics controls when
Temporal Response is off, and hide Glow Color when Reactive Glow is zero.
Sight Relight hides Specular Tightness when Specular Intensity is zero;
shared shadow, occlusion/bounce and diagnostic controls remain available.
Existing sprite atlas controls remain available, including single-column
and single-row sheets.

Texture Channel Pack, Pattern Studio (including Living), Baked PBR,
Voronoi Assembly and TFX Texture Mask use descriptive texture input
labels. The native channel indices and saved channel settings are
unchanged; transition A/B remain reserved native inputs.

### Anime4K — trained restoration and 2× upscaling

Original small Anime4K CNN weights, converted to native OBS GPU passes:
two same-size restoration shaders and a dedicated dimension-changing
**hypershader: Anime4K 2x (S)** video filter. See the
[Anime4K guide](docs/anime4k.md) for usage, provenance and limitations.

### Simulation Studio

The [Pressure Fluid filter](docs/simulation-studio.md) uses the existing
eight-pass GPU graph scheduler for persistent two-dimensional velocity,
pressure and pigment simulation, with audio/video forcing, buoyancy,
and divergence diagnostics. It requires no separate Vulkan runtime.

### Cel Atelier collection

Six original Anime4K-inspired sources and filters with 57 adjustable
controls, bounded residual sharpening, cel pigment and tangent-guided
strokes. See [Cel Atelier](docs/cel-atelier.md) for controls and scope.
These are native image effects, not learned upscaling.

### Latent Studio collection

Three procedural sources and three native video effects inspired by the
supplied Pix2Pix architecture analysis, with 61 adjustable controls.
See [Latent Studio](docs/latent-studio.md) for the controls, presets and
scope. These are visual effects, not learned image-to-image inference.

### Stratos atmospheric scattering collection

Six original curved-shell, analytic optics and image-space scattering
effects based on the supplied glsl-atmosphere design report.
See the [Stratos guide](docs/stratos.md) for controls and scope.

### Lookdev studio collection

Six original procedural scene-inspection, splat-inspired and video effects
based on the supplied image-blaster shader brief. See the
[Lookdev guide](docs/lookdev.md) for controls and scope.

### Type Studio — live typography

Qt-enabled builds include a dedicated **hypershader: Type Studio** OBS source:
real installed-font text, a cached signed-distance text mask, five GPU
materials, adjustable stroke weight, outline and glow, plus video-filled
lettering and compatibility with the existing Living Field reaction graph.
See the [Type Studio guide](docs/type-studio.md).

### Precision Studio

**Mandelbrot Explorer** adds an opt-in 70-fractional-bit fixed-point
camera and iterative arithmetic for deep fractal zooms. Use the fast
float mode for ordinary rendering, or exact coordinate words and the
deep mode for precision experiments. See [Precision Studio](docs/precision-studio.md)
for controls, the decimal coordinate converter and performance limits.

### Foundry typographic collection

Six original procedural drafting and video-filter effects inspired by
the supplied img2bez design brief. See the [Foundry guide](docs/foundry.md)
for controls, starting presets, and the distinction between raster
appearance and actual vector outline fitting.

### Taiko rhythm and PCB collection

Six original hardware-inspired native effects: Capacitive Drum Resonance,
Timing Window Caustics, SPI1 Bus Arbiter Lattice, DMA Strip and RGB565,
Percussive Structure Tensor and Capacitive Touch Field Relief.
See the [Taiko guide](docs/taiko.md) for controls, suggested presets,
alpha behavior and the distinction between simulated rhythm and live input.

### Aurelia atmosphere collection

Five original procedural sources: Aurora Veil, Stellar Nursery, Event Horizon, Cloud Sea and Karman Sky. See [Aurelia controls and limitations](docs/aurelia.md).

## Visual shader builder

`tools/shader-builder/` contains a standalone visual graph builder for constructing hypershader shaders from reusable nodes.

The web editor supports New, Load, Save, Export, palette search, pan/zoom,
wire editing, inline numeric inputs, vector and boolean properties, and
50-step undo/redo (Ctrl+Z / Ctrl+Shift+Z). OBS-only nodes are marked in
the palette; use Previewable only to hide them. The browser AI Pilot
is disabled unless its local text-generation backend is connected.
Failed or invalid replacements retain the current graph. Native Graph
Studio also offers an Add node menu and persistent canvas guidance.
The Texture Workbench validates precision/filename combinations before
starting and shows indeterminate progress during local jobs.

Current builder work includes:

- native graph-to-effect generation,
- a real WebGL2 preview path,
- named colormaps,
- deterministic graph serialization,
- compile feedback from real libobs,
- native/browser contract checks,
- repair-prompt plumbing for invalid generated shaders.
- a **Reload Saved** action for the selected active hypershader instance.
  It checks that the file open in the editor is the saved, unmodified .effect,
  then uses the existing immutable-revision Apply flow, native compile feedback
  and previous-selection rollback on failure. It does not auto-watch files,
  broadcast changes to multiple filters, or discard unsaved edits.

### Compact Shader Lab (Twigl imports)

The standalone Visual Builder includes a [Compact Shader Lab](docs/compact-shader-lab.md)
for Classic, Geek, Geeker and Geekest GLSL, with live WebGL2 preview, feedback,
source-bearing and public snapshot URL import, native effect export, local
share links, image/video capture and bounded GPU sound-shader synthesis.
The native OBS Builder can open or paste the generated candidate and validate
it before Apply. This is an external dialect adapter, not a new OBS runtime.

### Optional local AI through Soma

The native Shader Builder offers **Generate with Soma** alongside its existing
local Qwen generator. In Soma, configure an authenticated loopback llama-server
model, enable shared inference and apply the shared model settings. hypershader
then submits its shader authoring or compiler-repair prompt to that explicitly
selected model. The response becomes a recoverable draft; native validation
and Apply remain separate user actions.

Soma is optional at build and runtime. Missing, disabled, busy, cancelled or
revoked requests do not trigger a fallback model or change the existing draft.
The native interface uses request tickets, bounded asynchronous polling and
explicit cancellation. No user memory, sensory context or model credentials
are exposed through the peer interface.

The isolated OBS 32.2 desktop test passed module discovery, refusal while
disabled, draft delivery, private native compilation, revocation and shutdown
with a deterministic HTTP fixture. Actual model generation was independently
verified in Soma; model-authored shader quality and visual correctness
remain unqualified. See [development checks](DEVELOPMENT.md#optional-soma-generation).

This is intended as a practical creative authoring surface, not a separate shader dialect. Generated output targets the same native hypershader runtime.

See [`docs/shader-builder-webgl-preview.md`](docs/shader-builder-webgl-preview.md) and [`tools/shader-builder/COLORMAPS.md`](tools/shader-builder/COLORMAPS.md).

The optional [Native Graph Studio](tools/native-graph/README.md) uses pinned QtNodes and the same graph catalog, portable .hsgraph format, and shader compiler. Enable `HYPERSHADER_NATIVE_GRAPH=ON` for a native Graph tab inside the existing OBS dock, or build the standalone application. The Graph tab can render a private live preview of the current graph snapshot, then build and validate a draft before you explicitly Apply it to a selected instance.

The same dock now includes [Particle Studio](docs/PARTICLE-STUDIO.md): a native dual-emitter/forces/lifetime/renderer graph with shape emitters, collisions, turbulence, editable curves, textured sprites and audio response, private animated preview, editable particle recipes and export of persistent GPU filters. The bundled Particle Fountain (GPU) preset exposes live properties without requiring the graph editor. Particle Studio can also compose a reviewed numeric recipe patch through Soma’s existing local inference peer interface, with explicit recipe update and separate native validation/application.

## Portable native effect bundles

`tools/effect-packager/pack.py` can package an existing native `.effect`,
local quoted shader includes, and explicitly listed assets into a deterministic,
hash-verified `.hs` archive. Extraction validates the archive into a **new
directory** without installing anything or overwriting OBS state. This is a
CLI pack/unpack utility, **not yet integrated into Shader Manager or the
builder**, and it is not a Shadertastic compatibility layer.

See [portable native effect bundles](tools/effect-packager/README.md) for
commands and limitations.

## Tessera — Spatial Instruments

Fourteen original depth-, matte- and flow-driven shader filters in the **Tessera**
collection. Add a compatible Sight producer upstream, enable shared snapshots,
and select the matching channel. Includes dolly/orbit and camera morph,
mask-confined puppet transforms, full transparent subject choreography,
RGB spatial coordinates, fragments, stipple, dissolve, depth-projected point
clouds, two-capture sculpture and temporal ink/memory/trail instruments.
See the [Tessera guide](docs/tessera.md) for setup, controls and limitations.
Uses screen-space warps and bounded relative-depth projection, not a calibrated
3D reconstruction or diffusion model.

## Reusing Live Latent Lab Sight signals

hypershader can consume **existing real MediaPipe Tasks tracking** from
Live Latent Lab: Sight without
launching another inference graph. This is opt-in; old OBS scenes keep the
native hypershader MediaPipe backend unless explicitly changed.

In OBS, add **LLL.sight Tracking** to your camera/source. Choose Face,
Body, Hands & gestures or Holistic, configure the matching model, and
publish to a named tracking channel (typically `face`, `body` or `hand`).
The overlay can be disabled while tracking continues.

Then add a **hypershader Filter** on the **same camera/framing**, turn on
**Use Sight shared snapshots (tracking, matte, text, flow, depth)**, and
select the matching **Sight Tracking Channel**. The picker discovers
configured channels, including idle channels, when properties open.

For hands, choose **Sight: Hand Highlights** for thumb/index markers or
**Sight: Hand Ripples** for fingertip-driven refraction and expanding,
decaying wavefronts. Hand Ripples replaces the former standalone Sight
Touch Field filter. Both shaders consume shared landmarks and pinch
strength without a second inference model. The ripple shader includes
strength, radius, rings, speed and pinch boost controls.

hypershader reads versioned, read-only snapshots through OBS's private
Sight receiver and uploads only changed points to its shader textures.

Shader-facing uniforms are described in
[shader authoring: Sight tracking](data/shaders/SHADERS.md). An existing
\`hs_landmarks\` / \`hs_face_present\` face shader can also use Sight's 478-point
face output (first 468 for the existing triangle topology). A 750 ms
signal expiry or missing/empty tracking clears the previous result; it does
**not** freeze a face or hand at the last position.

Sight owns all face, pose, hand, gesture and expression inference. Only one
tracking source/producer is needed per channel in a given OBS process.
hypershader's native models, depth and shader feedback remain independent.
The Sight connection does not magically align landmarks between differently
cropped/resized sources. Depth Camera can share relative inverse depth in Original source mode.

For a real foreground mask, put one enabled Sight **Subject Cutout (U2Net)**
upstream of hypershader on the same source. Select Sight's
**Diagnostic view → Original source** to avoid changing the input video,
then enable the same Sight tracking/matte switch in hypershader.
The shader receives the stabilized inference-resolution mask through
`hs_segmentation`; check `hs_sight_matte_present > 0.5` before sampling it.
The same mask also supplies `hs_sight_subject_bounds`, `hs_sight_subject_center`,
`hs_sight_subject_coverage`, and `hs_sight_subject_present`. Select **Sight: Subject
Frame** for an optional native corner-bracket/centroid/coverage overlay.
A separate `hs_sight_motion_energy` / `hs_sight_motion_present` pair reports
whole-input luma difference at inference cadence. **Sight: Motion Pulse**
uses it for subject tint/edge glow with optional audio beat modulation.
An optional Sight Text Obfuscation producer upstream can
supply local OCR line geometry (`hs_sight_text_present`, `hs_sight_text_count`,
`hs_sight_text_mask`, `hs_sight_text_bounds`). Set its Treatment to Original source
and use **Sight: Text Scramble** for animated synthetic noise, opaque
black, or a mask preview. No recognized strings reach hypershader.
The optional **LLL.sight Spatial Motion (DIS)** filter can publish
a local 32×18 optical-flow grid. Put it upstream of hypershader
in Original source mode and use **Sight: Flow Warp**, **Sight: Flow Echo**, or
**Sight: Flow Sparks**, or consume the
grid in native shaders. No extra optical flow is computed by hypershader.
Consecutive Original-source Sight analysis filters may be stacked in either
order before hypershader. Transformed/unknown filters block deeper data;
use one enabled producer per type. Flow Sparks can target the subject or
background with the shared matte. Add **LLL.sight Depth Camera (Depth Anything)** in Original source (share depth) mode for
relative inverse depth. **Sight: Depth Glass** offers depth-band ripple
refraction with discontinuity checks and optional subject protection.
Flow Sparks optionally uses a chosen depth layer
with silhouette gating. Signals are independently fresh, not
frame-synchronized. No second model is started. See [the shared matte contract](docs/sight-matte-contract.md)
for geometry, freshness and verification details.

### Sight depth lighting and reflections

**Sight: Depth Relighting** is a single-pass filter for directional/point
lighting, fill, rim, specular, contact shadows, ambient occlusion,
local colour bounce and approximate screen-space reflections. It uses
Sight's existing relative inverse depth, not a game engine G-buffer
or a second model. Optional subject/background restriction uses
the shared matte. Reflection Strength defaults to zero. Independent directional or point fill lights have their own position and contact shadows; Opposing key remains the default. In Play, key and fill position pads adjust their respective lights, and Lighting rhythm can add three non-destructive Timeline or live-audio modulation routes without changing base intensities. See [lighting controls](docs/sight-relighting.md).

**Sight: Temporal Reflections** is a separate reflection-only graph.
Use Depth Camera in Original source (share depth) mode, then optionally
Spatial Motion in Original source mode, then hypershader with shared
Sight snapshots enabled. Fresh reflections remain available without
eligible history; the history gate requires linked motion and rejects
known certified content contradictions. Unknown certification does not
disable ordinary video. The two full-resolution RGBA16F ping-pong passes
add about 63.3 MiB of logical persistent colour storage at 1080p,
excluding capture/compositor and driver overhead.

Both effects share **Trace Quality**: Full (24, default), Balanced (16),
Economy (8), and Resolution adaptive (8–24 march samples). Rays stop
at the normalized depth ceiling; coarse modes reuse Full spacing
when the reachable interval fits their cap. These are spatial sample
budgets, not live GPU latency controllers. Full remains preferable
for thin targets. Lower modes can miss or change intersections.

[Setup, controls, limitations and reproducible benchmarks](docs/sight-relighting.md).
Linux NVIDIA qualification used RTX 2070 SUPER OpenGL and actual CUDA
Depth Anything V2; 48/48 termination comparisons and 48/48 refinement
comparisons passed. The refinement recovered 199,475 Full-reference
hit observations across the synthetic test matrix, not unique pixels
or physical ground truth. The GPU timestamp probe measures just the
hits technique; it is not whole-filter or inference latency. The
contact-shadow assertion in the real-model fixture was variable on
the first run and passed on retry. No demonstrated live flicker
reduction or hardware ray tracing is claimed.

The bridge has been exercised in isolated **real OBS/libobs/OpenGL** sessions
with actual Sight tracking producers, including the consolidated Tracking
filter and Hand Ripples. Tests confirm native-size hand landmarks, evolving
ripple pixels, no-signal passthrough and signal-expiry clearing. An existing
headless teardown warning remains unresolved. This is not yet
a manual acceptance test in the normal OBS GUI. No automatic plugin
installation, activation, or model transfer is performed.

## OBS and platform compatibility

| Area | Current state |
| --- | --- |
| Linux | Primary development and real libobs/OpenGL verification target |
| Windows | Both OBS32/33 native build/package targets passed |
| macOS | Intel and Apple Silicon passed the last completed shared build/package matrix; interactive rendering remains unqualified |
| OBS 31 / 32 | Main development compatibility baseline |
| OBS 33 | Linux, Windows and both macOS architectures passed the last completed shared SDK build/package matrix |
| HDR / 4K / diverse GPUs | Not comprehensively characterized yet |

At `744b27b`, the [shared CI run](https://github.com/myrqyry/hypershader/actions/runs/48789305255) passed all eight OBS 32.2.0/33.0.3 platform build/package jobs; the [baseline CI](https://github.com/myrqyry/hypershader/actions/runs/48789304445) also passed. These results apply to that commit, not subsequent local changes or interactive Qt/ML qualification. The aggregate collection job was skipped; these are not published releases.

At `2e28230` (December 25), [shared CI](https://github.com/myrqyry/hypershader/actions/runs/51961733365)
passed both Windows x64 and Intel macOS caller targets for OBS 32.2.0 and
33.0.3. Both Linux caller package verification jobs failed and both
Apple Silicon caller jobs were cancelled. The [separate baseline CI](https://github.com/myrqyry/hypershader/actions/runs/51961732899)
passed Windows, macOS and the optional curve authoring tools, but the
Linux OBS31 project identity check failed. The newer revision is therefore
not a completed green cross-platform matrix. Face Art has independent
[native effect qualification](docs/face-art.md).

Generated platform variants are currently local-only pending review. Their previously documented direct-load include limitations remain unresolved.

## Render target lifetime reuse

Named filter graphs support explicit current-frame transient targets.
Compatible nonoverlapping lifetimes can share a physical texture;
persistent history and baked geometry remain separate. Detail Pixel Art,
Particle Fountain and Voronoi Assembly now use this allocation contract.
Native Linux tests on Mesa and NVIDIA verified the converted effects;
exact pixel comparisons cover Pixel Art and deterministic Voronoi states,
and the particle simulation passed its behavioral regression. At 1080p
SDR one instance of each saves about 10.55 MiB of logical texture payload,
not measured driver VRAM or a frame-rate improvement.
See [render graph lifetime rules](docs/TWO-BUFFER-GRAPH.md).

## Declarative multipass authoring

The repository CLI can validate and generate native named-pass filter
effects from versioned pipeline JSON with explicit buffer sizes,
precision, baked passes and current/previous dependencies. See
[Pipeline authoring](docs/PIPELINE-AUTHORING.md) for a runnable example.
The optional native **Pipeline** tab (Graph Studio build) adds editable
source, reflected pass connections, memory inspection, CPU helper
traces, analytic Jacobians and generated derivative helpers, exact constant
folding, editable typed expression graphs, optional generated-artifact
caching, quality variants, reusable GGX/Smith material helpers and
managed native validation. The existing
single-pass visual graph compiler is unchanged.

For embedding in another libobs application, the optional frontend-free build uses `ENABLE_QT=OFF` and `ENABLE_FRONTEND_API=OFF` and exposes a headless ABI marker. See [development instructions](DEVELOPMENT.md#embedding-the-native-runtime-in-another-libobs-application).

## Build and install

### Linux prerequisites

A typical development setup needs CMake, Ninja, pkg-config, OBS development headers and the usual graphics/build dependencies.

```bash
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  cmake ninja-build pkg-config python3 binutils libobs-dev libcurl4-openssl-dev libx11-dev \
  libegl-dev libgl-dev libglx-dev libopengl-dev qt6-base-dev
```

Additional verification tools used by the repository include `jq`, `clang-format`, Node.js/npm, Python, Xvfb and gersemi.

### Build

The preferred desktop OBS build uses the frontend-enabled local install preset:

```bash
cmake --preset ubuntu-local-install-x86_64
cmake --build --preset ubuntu-local-install-x86_64
```

Or configure manually:

```bash
cmake -S . -B build \
  -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DENABLE_QT=ON \
  -DENABLE_FRONTEND_API=ON \
  -DUSE_ONNX_RUNTIME=OFF \
  -DAUTO_ENABLE_ONNX_RUNTIME=OFF \
  -DOBS_PLUGIN_DESTINATION=bin/64bit \
  -DOBS_DATA_DESTINATION=data

cmake --build build --parallel
```

To include the optional native Graph and Particle Studio tabs, configure with Qt 6 development dependencies, `-DENABLE_QT=ON -DENABLE_FRONTEND_API=ON -DHYPERSHADER_NATIVE_GRAPH=ON`. This builds the pinned QtNodes dependency; the ordinary shader runtime does not require it. Node.js is needed for the existing shader graph compiler, not Particle Studio. See the [native editor build instructions](tools/native-graph/README.md).

### Install locally

Install only into the user plugin directory while developing. Use a clean checkout for distributable packages; ignored local shaders may still be copied by the installer. On Linux, the supported development installer replaces files atomically and can run while OBS is open.

```bash
./install.sh build_x86_64
```

For the manual `build` directory above:

```bash
./install.sh build
```

Only one build of the plugin should be installed at a time. Remove or move aside the previous installation before installing the renamed build. This development release does not migrate prior module configuration or effect archives.

Do **not** install development copies into system OBS plugin directories. A stale system copy can win plugin discovery and make a new local build appear broken or unchanged.

`install.sh` installs an already-configured and built CMake directory or a
structured Linux package. For example:

```bash
./install.sh build_x86_64
# Or install into an isolated directory for testing:
./install.sh build_x86_64 /tmp/hypershader-install-test
```

The installer stages CMake installations and the incoming overlay before publishing files, preserves nested resources and runtime libraries, copies the license when supplied, and checks that dual-layout modules match. It rejects frontend-free embedding modules, which omit Type Studio and the authoring dock; those belong in a separate host rather than the desktop OBS plugin directory. Each replacement is an atomic rename rather than an in-place overwrite. Back up the previous package outside the plugin search path before upgrading. OBS can remain open; reopen it to load the new module. Existing mapped libraries retain their original bytes, but files opened later can see new resources. This is not hot reload or an all-or-nothing package-generation swap. Close OBS before direct CMake installs or incompatible layout changes. A modern-only OBS 33 package installs only
the root module; move aside a previous legacy installation before using it.
It does not build the plugin, remove old local
presets, or turn a development checkout into a redistributable package.

### Stage a public-alpha candidate

Do not package the private working tree. To stage an isolated **candidate**
from a specific committed revision:

```bash
python3 scripts/stage-release-source.py --ref HEAD --output /tmp/hypershader-candidate.tar
mkdir /tmp/hypershader-candidate
tar -xf /tmp/hypershader-candidate.tar -C /tmp/hypershader-candidate
```

Build and package from the extracted directory, not the original checkout.
The candidate inventory in `scripts/release-assets.txt` pins the Git blob
of every tracked data file. Added or modified tracked assets require
deliberate inventory review. Ignored/uncommitted files and Git history are
not exported. Bundled ONNX, external tensor and TFLite binaries are withheld
pending redistribution review; native model inference requires separately
obtained compatible models. Core shaders do not require those binaries.

This is a mechanical staging boundary, **not** legal approval of the
included assets, a secret audit, or permission to publish. Historical
assets in the original repository still require separate review before
changing its visibility.

## Using hypershader

After installing and restarting OBS:

1. Add **hypershader Filter** to an existing source, or add a **hypershader Source** directly.
2. Choose a **Category** and optionally filter by **External Plugins**, then select a **Shader Preset**.
3. Tune the shader-generated controls. Read the shader-provided Notes and Credits for provenance and usage.
4. Use **Global Overrides** for host animation speed, opacity, and effect blending.
5. For shaders that request texture channels, configure the corresponding optional input slots.
6. For an authored file outside the bundled library, choose **Custom File**.

Sources, Filters, Transitions and named collections retain their complete
membership. Use the separate **External Plugins** filter to show effects
that require LLL.sight or Timeline, effects with no declared required
external plugin, or all effects. Native audio, textures, native Face Mesh
models and optional plugin enhancements are not external plugin requirements.
A required plugin flag describes the shader's dependency, not whether that
plugin is installed or providing a valid signal. The curated catalog has
249 effects: 136 Filters, 71 Sources and 42 Transitions; 31 have a Sight
requirement, one (Crowd Glow) has a Timeline requirement, and 217 have no
declared required external plugin. These flags do not imply that the
effect needs no other inputs. Custom effects are not automatically
classified. The Qt Shader Manager offers the same independent filter.

Shader categories and friendly names are presentation-only. Stored shader paths and preset IDs remain stable so browsing the library does not rewrite existing scenes.

## Writing a native hypershader shader

The simplest native shader can use the convenience `hs_shade_pixel` wrapper:

```glsl
#include "../stdlib/hypershader_standard.glsl"

uniform float speed; // @min 0.0 @max 2.0 @default 1.0 @label "Speed"

void hs_shade_pixel(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / hs_resolution.xy;
    vec3 color = 0.5 + 0.5 * cos(
        hs_time * speed + uv.xyx + vec3(0.0, 2.0, 4.0)
    );

    fragColor = vec4(color, 1.0);
}

HYPERSHADER_PIXEL_WRAPPER
```

hypershader can also use complete OBS techniques/passes directly; `hs_shade_pixel` is a convenience form, not a required architecture.

### Metadata controls

```glsl
uniform float intensity; // @min 0.0 @max 3.0 @default 1.0 @step 0.01 @label "Intensity"
```

### Audio bindings

```glsl
uniform float pulse; // @audio "bass" @gain 3.0 @smooth 0.95
```

Supported high-level audio tags include `bass`, `mid`, `treble`, and `level`.

For the full authoring contract, see:

- [`data/shaders/SHADERS.md`](data/shaders/SHADERS.md)
- [Shader capability roadmap and verified primitives](docs/SHADER-CAPABILITIES.md)
- [Native shader vocabulary and custom shader migration](docs/NATIVE-SHADER-API.md)
- [`data/shaders/OBS_SHADER_SYNTAX.md`](data/shaders/OBS_SHADER_SYNTAX.md)
- [`docs/TWO-BUFFER-GRAPH.md`](docs/TWO-BUFFER-GRAPH.md)
- [`docs/GLOBAL-SHADER-COMPOSITING.md`](docs/GLOBAL-SHADER-COMPOSITING.md)

## Optional native integrations

The core shader runtime does not require the heavier optional integrations.

- **Qt / OBS frontend API** — enables the frontend dock and related UI tooling when configured with `ENABLE_QT=ON` and `ENABLE_FRONTEND_API=ON`.
- **ONNX Runtime** — optional MediaPipe/ML path. Real deployments require a compatible runtime and a verified loader path, not only build-time headers. See the [ONNX deployment checks](DEVELOPMENT.md#onnx-runtime-mediapipe-build).
- **LiteRT** — optional native LiteRT support, requiring an explicit LiteRT SDK/runtime configuration.

These paths are intentionally opt-in or dependency-detected and have different verification depth from the base shader runtime.

## Verification

[Build and test](.github/workflows/ci.yml) checks README links, the pinned
OBS SDK contract, shader metadata, installer behavior, source-export
fixtures and the platform-specific build payloads.
[Shared native CI](.github/workflows/obs33-compatibility.yml) uses the
pinned shared OBS plugin workflow for OBS 32.2.0 and 33.0.3 on Linux,
Windows x64, macOS ARM64 and macOS Intel. The existing OBS 31.1.1
baseline remains in place. Linux shared packages must pass the real
root/Beauty Studio/Tessera/Aurelia render corpus (205 effects in this
inventory; 37 is the minimum floor), including exact per-effect receipts,
pixel readback and fallback contracts. Transition and Stream Restoration
collections use separate probes. Shared packages use version-specific layouts, the reviewed
asset inventory, license and archive checksums. The base configuration
does not enable the optional Qt builder or ML runtimes.
See [shared CI qualification](docs/SHARED-CI.md).
The [December 15 native corpus checkpoint](docs/SHIPPED-SHADER-AUDIT.md#native-corpus-checkpoint--2026-12-15) passed all 149 effects in the local software-renderer configuration.


hypershader has accumulated a fairly large set of deterministic and real-renderer checks because shader code that merely compiles is not enough.

Examples:

```bash
# Native architecture / metadata / settings
node scripts/validate-static.js
python3 scripts/verify-native-boundary.py
npm run verify:settings

# OBS 32 / 33 image-channel compatibility
bash scripts/verify-image-channel-compat.sh

# Visual builder
npm run verify:shader-builder
npm run verify:shader-builder:obs
bash scripts/verify-shader-builder-browser.sh

# Native catalog and required-plugin navigation
bash scripts/verify-shader-categories.sh
bash scripts/verify-category-picker.sh /path/to/hypershader.so "$PWD/data" --inputs
bash scripts/verify-shader-manager-catalog.sh
# Native GPU/render paths
scripts/verify-two-buffer-graph.sh
scripts/verify-two-buffer-example.sh
scripts/verify-global-compositor.sh
# Recent native regressions (pass an actual built module path)
bash scripts/verify-transient-graph.sh /path/to/hypershader.so "$PWD/data" all
bash scripts/verify-audit-regressions.sh /path/to/hypershader.so
bash scripts/verify-cold-start-dock.sh /path/to/hypershader.so
bash scripts/verify-performance-panel.sh /path/to/hypershader.so


# Shared Sight signal and hand ripple integration (explicit fixtures for live checks)
bash scripts/verify-sight-interop.sh
```

Many of these start real libobs/OpenGL sessions under Xvfb and inspect rendered pixels or actual OBS properties. They are deliberately stronger than source-text checks, but they still do not establish universal performance, HDR correctness, or visual parity across every GPU and OS.

Some historical tests still expect externally supplied presets. The initial snapshot has been qualified with the native boundary, static, settings, installer, shader builder and original-instrument renderer checks; other tests require separate requalification.

See [development notes](DEVELOPMENT.md) for build details.

## Useful documentation

- [`data/shaders/SHADERS.md`](data/shaders/SHADERS.md) — shader authoring guide
- [`data/shaders/OBS_SHADER_SYNTAX.md`](data/shaders/OBS_SHADER_SYNTAX.md) — OBS shader syntax and platform notes
- [`docs/SHADER-NAMING.md`](docs/SHADER-NAMING.md) — categories, friendly names and compatibility behavior
- [`docs/GLOBAL-SHADER-COMPOSITING.md`](docs/GLOBAL-SHADER-COMPOSITING.md) — global animation and compositing controls
- [`docs/TWO-BUFFER-GRAPH.md`](docs/TWO-BUFFER-GRAPH.md) — native A/B and ordered persistent graphs
- [`docs/NATIVE-SHADER-API.md`](docs/NATIVE-SHADER-API.md) — runtime uniform and diagnostic contracts
- [`docs/sight-relighting.md`](docs/sight-relighting.md) — Sight lighting, reflections, quality budgets and verification
- [`CHANGELOG.md`](CHANGELOG.md) — unreleased changes and qualification boundaries
- [`docs/audio-visualizer.md`](docs/audio-visualizer.md) — audio visualization presets
- [`docs/SHADER-NOTES-CREDITS.md`](docs/SHADER-NOTES-CREDITS.md) — per-effect notes, credits and provenance

- [Astral Optics](docs/astral-optics.md) — six native optical effects and captured previews.
- [Book of Shapes](docs/book-of-shapes.md) — six native plotter-style generators and video filters.
- [Cloud Lab](docs/cloud-lab.md) — six native volumetric sky generators and atmospheric video filters.
- [Material Studies](docs/material-studies.md) — six native physical-surface generators and tactile video filters.
- [BX3D Codec](docs/bx3d-codec.md) — six native 8-bit 3D tile-codec generators and signal-driven video filters.
- [Editable diffusion curves](docs/diffusion-curves.md) — document
  format, local authoring, harmonic reconstruction and texture bundles.
- [Voronoi Assembly](docs/voronoi-assembly.md) — effect architecture,
  native qualification and shader-switch investigation.

### Project-local engineering skills

- [Numerical effects](.agents/skills/hypershader-numerical-effects/SKILL.md)
  — GPU solvers, generated effects, data textures and numerical parity.
- [Reactive parameters](.agents/skills/hypershader-reactive-parameters/SKILL.md)
  — shader replacement, automation and optional native inputs.

Use the narrowest applicable skill. Technical contracts and verification
commands remain in the existing documentation and DEVELOPMENT.md.

## Contributing

Pull requests are welcome. Keep changes narrow and preserve the native hypershader model: compatibility adapters should adapt external formats into the runtime rather than turn the runtime into a clone of another shader host.

When changing shader behavior, prefer a real renderer regression when practical. When changing platform/runtime compatibility, verify against the relevant OBS ABI rather than assuming a successful compile proves runtime compatibility.

## License

The repository includes the GNU General Public License version 2 text in [`LICENSE`](LICENSE). Runtime third-party notices are collected in [data/licenses](data/licenses/README.md). Individual shaders may carry additional attribution/license notes; see their headers and [`docs/SHADER-NOTES-CREDITS.md`](docs/SHADER-NOTES-CREDITS.md).

**Sight: Baked PBR** adds local HypBR surface maps to semantic regions
using a repeat-safe packed atlas and the native depth/matte/persistent-UV
bridge. See [setup and atlas packing](docs/sight-baked-pbr.md).

### Shared CI qualification candidate

The OBS32/33 compatibility workflow uses the shared engine at `d97fd3f`
for SDK provisioning, compilation, staging verification and archive
readback. Project-specific rendering/functional gates, asset rules and
source selection remain in the small caller hooks. The original OBS31
workflow remains available. Hosted qualification of this engine pin and
source revision is separate from the earlier successful matrix; see
[shared CI](docs/SHARED-CI.md).

### Stream Restoration

The Stream Restoration collection contains an original, lightweight
SDR filter for compressed video: edge-aware four-neighbor smoothing,
locally bounded detail enhancement and adjustable vibrance. Compare
amount and Split position reveal the original on the left and enhanced
image on the right. It does not resize, perform learned reconstruction,
or guarantee removal of codec blocks/banding. Translucent pixels pass
through unchanged. The effect uses only five source samples and no
additional runtime or history buffer.

**Adaptive Restoration** is a separate SDR filter in the same collection.
Choose Compressed video, Anime, Live action, or Retro / bypass.
Anime favors gentle line/flat-region cleanup; Live action reduces
smoothing to retain texture. Economy uses five samples, Balanced can
add four diagonal band-smoothing samples, and High can add another four
longer-radius samples. Auto selects High at up to 720p pixel count, Balanced at up to
1080p pixel count, and Economy above that. Sustained OBS average frame
time at 90% or more of its frame budget for one second caps Auto at
Economy; three seconds at 75% or less releases the cap. Manual tiers
ignore it. A source-owned worker samples at 4 Hz only while native
draws supply a fresh heartbeat; the draw reads an atomic cached result,
not OBS timing APIs. Missing or stale measurements fall back to the
resolution tier. Optional Patch denoise (High) compares three-pixel patches at four
nearby candidate offsets. It is off by default and costs up to twelve
extra source samples (25 total with all stages enabled). Economy and
Balanced skip it, including when Auto is capped. This is a bounded
local patch-similarity approximation, not a full non-local means
implementation. For stronger denoising, optional Non-local means (High)
uses every candidate in a 5×5 search window and compares 3×3 RGB patches
using an adjustable similarity bandwidth. NLM takes precedence over
Patch denoise when both are nonzero, not an additional stacked stage.
It defaults off; the full search can add 225 source samples (238 total
with the other stages), so it is considerably more expensive. Use Auto
to allow the existing frame-budget cap to bypass it. Manual High is
explicitly ungoverned. Economy, Balanced, seek suspension and non-SDR
bypass NLM; non-opaque reference patches are untouched by NLM and
non-opaque candidates are excluded. Existing settings retain their
original behavior.
Suspend during seek defaults on for Adaptive Restoration attached to
Streaming Media Source. The existing worker polls the exact parent's
read-only seek activity hint at 4 Hz; the native shader temporarily
returns its input unchanged. This affects all quality tiers unless
explicitly disabled. A direct seek has a 750 ms advisory window,
not a decoder-completion guarantee. Indexed reopening also reports
activity. Missing, stale or differently bound hints do not suspend.
No playback settings or source enabled state are changed.
This is frame-budget pressure, not GPU utilization,
automatic content classification or a guaranteed FPS target. Band smoothing is a lightweight spatial heuristic,
not a port of hdeband or NLMeans. HDR, unknown native color metadata,
partial alpha and retro mode bypass. Existing Stream Restoration
settings are unchanged.

### Optional RAVU-Zoom scaler

The separate native Local RAVU-Zoom (RGB) filter scales SDR inputs
1.25–2x using locally prepared upstream reconstruction and anti-ringing
LUTs. Missing assets use ordinary bilinear scaling. The optional
converter and host are included; LGPL upstream weights and generated
shader are not bundled. See [local preparation and qualification](docs/ravu-local.md).

**Pixel Art — Palette Voting** is a separate native filter using four stratified
color samples, hue-aware OKLab palette matching and deterministic majority
voting in a reduced GPU atlas. See [Palette Voting](docs/palette-voting.md).

**NuMo Studio** adds three native procedural sources and three video filters inspired by the supplied NuMo9 portfolio. See [NuMo Studio](docs/numo-studio.md).

**Diffusion Studio** includes animated Bézier ribbons, persistent Liquid
Pigment, constrained video painting and chromatic contours.
The optional local [Diffusion Curve Editor](docs/diffusion-curves.md)
supports editable cubic artwork, analytic source export, offline harmonic
rendering, progressive GPU filter export and texture-backed atlas
updates without recompiling the effect.

See [Diffusion Studio](docs/diffusion-studio.md) for the effect collection.
ect collection.

### VCR DNA Generative & Filter Shaders

The shader library includes four native `.effect` implementations under `data/shaders/root/` with generated Windows and macOS variants under `data/shaders/platform/windows/` and `data/shaders/platform/macos/`:

- `gen_bipolar_tracking_horizon.effect` — Dual-band split-horizon tracking lanes with bidirectional comet advection, exponential tail decay, and audio-reactive sweep speed (`level`) and phosphor bloom (`treble`).
- `gen_seven_channel_carrier.effect` — Seven-channel harmonic carrier ring buffer with periodic RF desync envelopes, horizontal sync-tear warp, and audio-reactive glow (`treble`).
- `filter.magnetic_tail_advection.effect` — Luminance-gated directional magnetic tail advection composited over `image` with alpha preservation, dry/wet `u_mix` passthrough, and audio-reactive tail gain (`level`).
- `filter.tri_phase_carrier_demodulator.effect` — Edge-energy-gated three-state horizontal phase-slip and YIQ chroma lag demodulator with contrast roll-off, alpha preservation, and audio-reactive phase slip (`peak`).

### Build, Variant Generation, Validation, and Install Commands

```bash
# Generate Windows and macOS platform variants
python3 tools/shader_tools/generate_platform_variants.py

# Static and native vocabulary validation
node scripts/validate-static.js
python3 scripts/test-native-shader-vocabulary.py

# Build and install into OBS Studio (~/.config/obs-studio/plugins/hypershader)
cmake --build build-rs -j
./install.sh build-rs
```
