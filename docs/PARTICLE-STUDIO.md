# Particle Studio — native hypershader filter authoring

## Getting started

The native dock gains a **Particles** tab when built with
`ENABLE_QT=ON`, `ENABLE_FRONTEND_API=ON`, and
`HYPERSHADER_NATIVE_GRAPH=ON`. It uses the existing QtNodes canvas
and the production ordered-pass filter renderer. The particle editor
does not need Node.js. The original Graph tab and standalone shader
editor remain available.

1. Open the normal hypershader dock and select Particles.
2. Edit the default connected Emitter → Forces → Lifetime → Renderer graph.
3. Press Preview to simulate the current snapshot on a private black
   320 × 180 canvas. Preview is continuously animated; refresh explicitly
   after edits. Leaving the tab, hiding the dock, or Stop preview releases
   the private display, filter, source and temporary shader revision.
4. Save the editable graph using Recipe > Save recipe (`.hsparticles`).
5. Add a hypershader **filter** to the desired OBS source, select that
   filter in the dock's Target instance list, then Build + validate.
   In Builder, explicitly Apply the validated shader. Preview and
   validation do not change the scene. The existing native revision
   tracking and rollback path handles shader application.
6. Recipe > Export filter writes a native `.effect` without touching
   the selected target.

The document is a separate version-1 domain, not a shader `.hsgraph`.
It validates four unique stages with three correctly typed connections,
finite bounded controls and positions, and rejects malformed or
disconnected graphs before replacement or export. Parameter ranges and
defaults come from the same bundled shader metadata used by native
OBS properties. Structural undo remains available; parameter-level
undo and arbitrary branching are not part of this first implementation.

## Compose with Soma

Open the collapsible **Soma · describe a particle look** section in the
Particles tab. Use the existing explicitly shared local Soma inference
service (the same one used by shader generation). Describe the desired
emitter, motion, lifetime, colors or audio reaction and click Compose
with Soma. The request is a bounded numeric schema derived from the
current native particle metadata and recipe values, not shader code.

Review or edit the returned JSON patch and its before/after values.
**Update recipe only** merges validated numeric changes into the current
four-stage graph, preserving unspecified values, topology, positions and
name. It does not update an OBS filter. Changes to the underlying recipe
invalidate the old draft; leaving the tab, closing the composer or
cancelling releases the inference ticket. Invalid types, unknown keys,
out-of-range values and fractional integer controls are rejected.
No model-generated paths or executable shader text enter the recipe.
No additional model, network service or cloud fallback is introduced.

Preview, save the editable .hsparticles recipe, or Build + validate and
then explicitly Apply through the existing Builder. Audio and sprite
inputs still need to be configured in the target filter. Authoring
produces a baked recipe snapshot, not live uniform modulation.

## Live preset versus authored recipe

**Particle Fountain (GPU)** is also a normal installed filter preset
(`data/shaders/root/filter.particle_fountain.effect`). It exposes 52
numeric controls and Clear / hold empty in the normal properties and
existing compatible live-control lanes.

Recipes instead compile these 52 values into literal shader expressions
after validation. This ensures that previous saved `param_*` values do
not silently replace the author's settings when applying a new revision.
Clear / hold empty remains a runtime control. Recipe parameters require
rebuilding to change; dedicated live uniform binding/modulation of
authored recipes is a follow-on, not currently implemented. Save the
recipe document for editable authoring; generated effect text is a snapshot.

## Expanded emitters, forces, curves and sprites

Existing v1 recipes load unchanged; new controls are optional and have
compatible defaults. There are still four typed stages and one shared
simulation/rendering chain.

- **Emitter:** A and optional B have independent birth origins, emission
  attempts, direction, speed, spread, shape and radius. B is enabled when
  its rate is positive; even and odd slots split the existing capacity.
  Both can emit from a disk (0), point (1), ring (2), box (3) or horizontal
  line (4). Shared lifetime and rendering settings apply to both.
- **Forces:** gravity, exponential drag, swirl and a time/position-varying
  turbulence vector field. Collision mode 1 confines particles to a
  configurable rectangle, and mode 2 bounces off its bottom edge as a
  floor. Center, half-extents and restitution define the boundary.
  Particles collide with the boundary as points, not one another.
- **Lifetime:** draggable opacity and size curves at normalized ages
  0%, 50%, 100%. Numeric knot controls edit the same values. Color
  interpolation has an adjustable midpoint. The curves are piecewise
  linear multipliers layered on the existing birth/end size and fades.
- **Renderer:** sprite mode 1 samples native channel 0 RGB and alpha.
  With no texture, the renderer falls back to procedural soft circles.
  Choose Recipe > Preview sprite image to test a local file on the
  private canvas, then refresh Preview. The file is preview-session
  state only: configure channel 0 on the actual filter after applying.
  Texture content is not embedded in the recipe or exported effect.
- **Audio emission:** choose mode 1 for level, 2 for beat or 3 for bass.
  Gain controls additional primary-emitter attempts per second.
  Configure the existing audio source and sound settings on the live
  filter. No new capture or FFT path is introduced. Private preview
  remains silent.

## Simulation contract

- Maximum 64 independent slots per filter, reduced at small dimensions
  to the capacity of the state target. Each particle owns two texels in
  an RGBA16F history, containing position/velocity and age/lifetime,
  deterministic spawn generation and quantized simulation clock.
- Named pass particle_state (1/8 per dimension) reads the previous state
  and advances existing particles using gravity, exponential drag and a
  tangential swirl field, optional turbulence and collision boundaries. Dead slots attempt to spawn with a per-step
  probability based on emission rate. The requested attempts/second
  is not a guaranteed count; occupied slots cannot emit.
- The stored shader-clock tick prevents duplicate integration across
  multiple draws within the same tick. The clock is quantized to 512 Hz,
  wraps every four seconds, and limits catch-up to 50 ms. Freeze stops
  integration; reverse playback is not simulated. Reset history, shader
  replacement and resize discard particle state.
- Named pass particle_sprites (1/4 per dimension) rasterizes the current
  slots into a premultiplied color/coverage field. Fade-in/out, birth/end
  colors and size interpolation use normalized age. Final Draw composites
  the field over the original input. The sprite target is transient
  through Draw (one RGBA16F surface); simulation retains its two
  history surfaces. At 1080p this saves 1,036,800 bytes of logical
  texture payload per instance, not measured driver VRAM. Newly
  compiled Particle Studio recipes inherit this contract. There is no CPU pixel readback or
  separate simulation worker in the production path.
- Positions and acceleration use normalized UV units; sprite radius uses
  canvas-height units with aspect-correct distance. At the reduced
  sprite pass the antialias footprint has a one-texel feather. The
  fixed-capacity per-pixel loop is not a high-count GPU sprite batch.
  Actual 1080p/4K physical-GPU frame cost is not established.
- This is a filter-only stateful effect. It uses the existing bounded
  graph allocator and render scheduler; no source/transition graph
  support is introduced. To use particles as a scene element, attach
  the filter to an ordinary OBS source such as a color source.

Linux X11/EGL private display is qualified. Windows display code exists
but is untested; Wayland/macOS preview is not enabled. The test preview
does not consume live scene textures, audio or Sight. Independent
branching/more than two emitters, particle-particle collisions, sprite
atlas animation, arbitrary curve knots, Sight integration and live
recipe parameter binding remain follow-on work.

The design was independently implemented from general emitter/modifier/
interpolator/renderer concepts (Spkgen inspiration); no Spkgen, SPARK,
Urho3D or Unreal code is copied.

## Qualification

```sh
scripts/verify-particle-recipe.sh
scripts/verify-particle-system.sh /path/to/hypershader.so
scripts/verify-graph-dock-obs.sh /path/to/hypershader.so
scripts/verify-shipped-shaders.sh /path/to/hypershader.so
```

The runtime probe uses a real isolated libobs/OpenGL session, measures
rendered sprites, continued life after emission stops, expiration,
gravity, freeze, clear, both origins, shape distributions, rectangular
and floor collision, turbulence, lifetime opacity, texture RGB/alpha
and actual PCM-level-driven births. The full OBS GUI probe exercises real particle
node controls, curve-handle edits, private sprite selection and fallback,
rejection without replacing the current document, filtered
preview pixels, managed validation and explicit application to one
selected filter, including a conflicting saved emission override.


### Soma composer qualification

The existing local loopback fixture exercises both actual OBS modules:

```sh
SOMA_PARTICLE_PROBE=1 scripts/verify-soma-host.sh /path/to/live-latent-lab-soma.so /path/to/soma/data /path/to/hypershader.so
```

Native recipe tests cover patch merge, unchanged document/edges, numeric
types/ranges, unknown fields and compilation. The isolated desktop
probe checks invalid model responses, valid draft without graph mutation,
stale baseline rejection, editable draft validation, explicit recipe
update, ticket cancellation on tab hide, native private compilation,
unchanged live target until explicit Apply, then real attached-filter
render readback (81 green pixels in the 128×128 target). The original
shader-generation interoperability probe, 34/34 native graph dock checks,
and particle simulation/rendering probe all passed. The inference
response is a deterministic authenticated local fixture; real LLM
quality is not established. A separate composed private-preview window
capture in the sandbox reported a compiled and running display but no
green pixels; the directly rendered attached-filter test passed instead.
Existing manual-recipe private preview pixel tests passed; the specific
composed-preview capture discrepancy remains unqualified. No live
installation or push, physical GPU performance or platform parity claim.

### Authored musical cues

With an authored Rhythm Fighter cue track imported into Timeline and
the existing **Follow Timeline musical clock** option selected, shader
`audio_beat` follows the maximum of the authored beat and accent
envelopes. Particle beat emission can use this existing lane; audio
level and bass emission continue to use the local audio inputs.
Missing or stale cue data falls back to local onset detection.
The native transport probe measured the shader uniform through rendered
pixels and checked pause, seek and clear; it does not establish actual
particle birth counts driven by an authored song or sample-accurate sync.

### Semantic music modulation

In Performance → Modulation matrix, the eight Music drivers map authored
Timeline beat, accent, vocal phrase, lyric emphasis, chorus, breakdown,
transition fill or silence tension to a bounded float control. Depth is a
positive fraction of the control's declared range, added to its saved
value and clamped. The route is local to the selected shader and does
not rewrite the base value. It works independently of Follow Timeline
musical clock and requires neither PCM capture nor a new provider.
The existing transport worker reads the matching timestamped cue
snapshot; render consumes a try-lock copy and does not call providers.
Paused, absent, cleared or expired cue data returns to the saved base.
The native transition path uses the same routes; it changes the
shader's visual parameters, not OBS transition progress or automation.
Actual two-plugin probe: 65/65 checks, shader base/chorus/breakdown red
channel 64/189/126, transition chorus 188 with green progress 128
unchanged. Controlled authored fixture, not a performance or
sample-accurate song synchronization benchmark.
