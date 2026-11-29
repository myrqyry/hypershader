# Advanced scene-graph-informed local shader candidates

Five independent shader implementations, based on the behavior and topology of
Plane9's locally inspected 2.5.1.3 scene packages. No original shader source,
scene files, textures, or preview images are included. Original scene-specific
licenses below are provenance, not a declaration that these recreations can
be redistributed; keep this collection local pending individual license review.

| File | Scene reference | Native graph | Deliberate differences |
| --- | --- | --- | --- |
| filter.rain_drops.effect | [Rain Drops](https://www.plane9.com/scenes/oueqiwcl), CC BY-NC-SA 4.0 | Half-resolution persistent signed FP16 height/velocity, transient gradient/normal, full-size refraction | Deterministic drop events, damped discrete wave integration, simple directional highlight; no original solver code |
| filter.fluid_warper.effect | [Fluid Warper](https://www.plane9.com/scenes/zpyhylso), CC BY-NC-SA 4.0 | Two half-resolution persistent FP16 fields: advected velocity plus previous luminance, then transported displacement | Source-edge and temporal luminance forcing, not a pressure-projected incompressible fluid solver or the original recurrence |
| filter.gear_silhouette.effect | [Gears In Silhouette](https://www.plane9.com/scenes/4zcjqb06), CC BY-NC-SA 3.0 | Two half-resolution transient FP16 masks/shadow, full-size composite | Analytic 2D gears rather than cloned 3D meshes; soft shadow and elliptical window, not original geometry |
| source.chromatic_smoke.effect | [Colored smoke](https://www.plane9.com/scenes/klomuceka9), CC BY-NC-SA 4.0 | Half-resolution persistent advected RGB pigment; quarter-resolution transient glow | Analytic flow and stereo RMS emitters, not the original linear solver or full audio texture injection |
| source.spectrum_ocean.effect | [Spectrum Ocean](https://www.plane9.com/scenes/mejnv9gp), CC BY-NC-SA 4.0 | Half-resolution persistent spectrum history, full-size perspective line raster | Eight measured native FFT bands with interpolation and history, not true displaced mesh geometry or the original bloom |

The current worktree is based on feature/source-render-graphs 5cfa74c. The
native engine already supports ordered persistent/transient stages, FP16
targets, per-pass resolution, live audio input and Reset History. No host
renderer changes, new dependencies, or cross-plugin interfaces are required.
Simulation and scroll rates are per graph frame, not invariant across FPS.

## Local usage (not installed by this work)

Use a HyperShader build that supports named ordered passes and stereo analysis.
With OBS closed, copy the desired .effect files to the existing user plugin
data/shaders/root directory. Keep them separate from distributable packages;
do not copy the Plane9 reference archives. On Linux native installations,
the usual root is
`~/.config/obs-studio/plugins/hypershader/data/shaders/root/`.
Choose a HyperShader Filter for filter.* files and HyperShader Source for
source.* files. Select the named shader in the picker. For the two audio
sources enable Sound and select an OBS audio source; for Chromatic Smoke also
enable Stereo Analysis (the host only defaults it on for Stereo Vectorscope).
Without stereo data Smoke deliberately falls back to mono RMS. Idle Emission
can be zero for audio-only pigment. Spectrum Ocean has a faint non-audio base
grid; its geometry responds to actual band energy. Reset History restarts the
simulation; the filter Effect Mix slider at zero passes video through, and
source Brightness at zero outputs opaque black.

## Test

```sh
scripts/verify-plane9-candidates.sh /path/to/staged/hypershader.so /path/to/staged/data
```

The runner creates an isolated copy of the supplied plugin data, stages only
these five candidate effects, and loads the actual native module. It checks
compile receipt, nonempty pixels, temporal variation, opaque output, default
controls, filter bypass/source darkness, and actual stereo/frequency response.
Audio test freezes animation time and resets history between silence and
220 Hz left / 220 Hz right (Smoke) or 220 Hz / 6 kHz (Ocean). It checks the
native stereo status and color dominance for Smoke. This tests actual OBS PCM
routing, not merely assigned uniform values. Set HS_PLANE9_LOG to retain the
log; set HS_PLANE9_PREVIEW_DIR to an existing directory for PPM readbacks.

Qualification: libobs 32.0.1 Linux OpenGL / Mesa llvmpipe, 160x96; headless
module from the 5cfa74c qualification. Normal installed OBS UI, non-Linux,
physical GPU/1080p60 performance, transparent filter inputs, visual parity
against actual Plane9 output, and production-length simulations remain open.
The isolated harness may log initial empty shader path and unavailable
MediaPipe backend messages; these effects do not use MediaPipe.

Remaining candidates: Fluid Painting / Fluid Beat (pressure projection and
dye injection), richer smoke/volumetrics, full 3D gear and shatter scenes,
true mesh Spectrum Ocean, particle systems and transitions. Reuse actual
native graph and audio capabilities; do not introduce duplicate engines.

## Actual render receipt

[Preview contact sheet](preview.png): test-fixture readbacks, not Plane9
screenshots. Rain and warp visibly distort the colored checkerboard, the
gear mask darkens it, Smoke shifts from blue left-only pigment to red
right-only pigment, and Spectrum Ocean's peak moves across the projected
grid with the test frequency. The preview is deliberately low resolution.

Final native test on the isolated headless module: five of five pass.
Rain/warp/gear zero-mix bypass: zero changed pixels. Smoke native stereo
status: left 0.453799 / right 0, then left 0 / right 0.45577; opposite
color dominance and 8,813 changed pixels. Ocean 220 Hz versus 6 kHz:
4,022 changed pixels with time frozen. Both audio effects successfully
requested history resets. The first stereo qualification failed with
Stereo Analysis disabled; enabling the existing option corrected it.
Final log: /tmp/hs-plane9-final.log (machine-local, may be ephemeral).

## Shared pressure-projection fluid effects (second batch)

| File | Scene reference | Native graph |
| --- | --- | --- |
| filter.fluid_painting.effect | [Fluid Painting](https://www.plane9.com/scenes/ifdzf1ap), CC BY-NC-SA 4.0 | Drifting gravity-like forces, projected velocity, advected pigment and refractive video composite |
| filter.fluid_beat.effect | [Fluid Beat](https://www.plane9.com/scenes/syewcdj0), CC BY-NC-SA 4.0 | Same solver, driven by native audio RMS, beat onset and low FFT band; no fabricated audio |

Both use the shared original `plane9_fluid.glsl` include. Copy it to
the existing plugin `data/stdlib/` directory alongside the other native
stdlib files, and copy the two .effect files to `data/shaders/root/`.
Fluid Beat needs Sound enabled and an audio source selected. Idle Emission
zero disables ambient injection; Effect Mix zero preserves original video.
Reset History clears the dye and velocity state. The diagnostic slider
Compare Divergence shows absolute velocity divergence before projection
(red) and after projection (green), using the same stencil and cell centers.

The graph uses all eight ordered stages: predict/advect velocity, five
Jacobi pressure iterations, project, advect dye; Draw refracts and composites.
Quarter linear resolution, signed FP16 storage, closed normal boundaries,
transient pressure targets with declared lifetimes and persistent velocity/dye.
Five cold-start iterations reduce divergence but do not converge to an
exactly incompressible field. A warm-start trial increased measured divergence
and was rejected; no unverified optimization retained. The method uses
per-frame steps and is not a physical-accuracy fluid simulator; grid-size
and frame-rate invariance, long-running stability and GPU frame cost are open.
No Plane9 solver code or assets included.

The native test exercises both filters, measures aggregate red/green
diagnostic output over six sampled frames, requires at least 10% reduction,
checks opaque output and bypass, and sends actual PCM to Fluid Beat with
animation frozen and history reset. The diagnostic is a quantized visual
readback, not a full floating-point divergence norm. No claims of exact
scene parity or full hardware qualification.

Final seven-effect native regression: all pass. Fluid Painting diagnostic
2,074,192 before / 1,754,112 after (15.4% decrease); Fluid Beat 999,216 /
856,784 (14.3%). Beat tone versus silence changes 13,911 of 15,360 pixels
with time frozen; silence after reset matches the upstream fixture within
the test threshold. Both zero-mix bypasses are pixel-identical.
[Fluid preview and diagnostic readbacks](fluid-preview.png).
Final machine-local log: /tmp/hs-plane9-fluid-final.log.

## Volume, fracture and extruded geometry (third batch)

| File | Scene reference | Implementation |
| --- | --- | --- |
| source.magic_smoke_box.effect | [Magic Smoke Box](https://www.plane9.com/scenes/9fviujmk), CC BY-NC-SA 3.0 | Persistent half-resolution RGB density transport, half-resolution 16-sample emission/absorption integral, full-resolution wire enclosure |
| filter.shatter_scene.effect | [Shatter Scene](https://www.plane9.com/scenes/vckzspxqge), CC BY-NC-SA 4.0 | Full-resolution transient inverse raster of independently rotated/translated/projected triangular pieces, explicit overlap depth ordering, original video reassembly |
| source.gears_3d.effect | [Gears 3d](https://www.plane9.com/scenes/xchbw4pe), CC BY-NC-SA 4.0 | Half-resolution signed-distance-style extruded gear geometry, bounded ray march, finite difference normals, quarter-resolution transient bloom |

All use the existing native graph scheduler, without host changes. Copy
only the desired candidate effects to the local plugin shader root as above.
Smoke Box is an autonomous generator; its volume is a bounded extrusion
of a real persistent 2D density field, not a 3D Navier-Stokes simulation.
It deliberately uses a cheaper independent flow instead of the eight-pass
fluid solver. Setting Smoke Emission to zero lets existing smoke dissipate;
Reset History removes it immediately. The box edges are retained.

Shatter Scene is a filter, not an OBS scene transition. It operates on a
live video sample, not a snapshot frozen at the start of the cycle. Set
Cycles Per Second to zero to scrub Manual Cycle Phase; both endpoints
restore the input. The inverse rasterizer evaluates a bounded 5x5 cell
neighborhood; translations are capped in cell units to avoid missed
fragments. This is projected rigid triangle motion, not a general 3D
fracture physics system. Effect Mix zero bypasses even mid-fracture.

Gears 3D is a generator with analytic extrusions, not imported meshes.
Marching is bounded to 80 steps; the approximate distance field uses a
conservative step factor. Gear thickness changes geometry; rotation,
metal highlights, glow and brightness are adjustable. No claim of exact
mechanical tooth contact or physically based material fidelity.

The expanded native regression checks actual smoke retention/reset with
emission off, exact image reassembly and bypass during fragmentation,
and a thickness change with animation frozen. The original seven
effects remain included. The test uses a 160x96 software OpenGL fixture;
full-resolution physical GPU costs and long-duration stability have
not been qualified. The fixed-size shatter search and ray marcher are
particularly important to profile before shipping.

Final native ten-effect regression: all pass. Smoke retained signal sum
491,574 with emission disabled; history reset reduced it to 57,065
(the box outline remains). Fracture changed 15,358 of 15,360 pixels;
both assembled endpoints and zero-mix mid-fracture are byte-identical
to the input. Gear thickness changes 3,688 pixels with animation frozen.
[Native volume and geometry readbacks](geometry-preview.png).
Final machine-local log: /tmp/hs-plane9-ten-final.log.

## Particle and lighting effects (fourth batch)

| File | Scene reference | Native graph |
| --- | --- | --- |
| source.gear_wall.effect | [Gear Wall](https://www.plane9.com/scenes/h1wjqcmw), CC BY-NC-SA 3.0 | Half-resolution rotating gear mask; quarter-resolution 24-tap radial light scatter |
| source.night_spirits.effect | [NightSpirits](https://www.plane9.com/scenes/8nvhwvj6), CC BY-NC-SA 3.0 | Two populations sharing persistent particle state, trail accumulation and glow |
| source.particle_worm.effect | [Particle Worm](https://www.plane9.com/scenes/dgjswljl), CC BY-NC-SA 4.0 | Moving emitter, per-particle velocity, curved trails, native beat and frequency modulation |
| source.fog_lights.effect | [Fog lights](https://www.plane9.com/scenes/3ct0preigb), CC BY-NC-SA 3.0 | Three drifting color fields independently fed by low/mid/high FFT groups, separate bloom |

Copy the two particle effects and shared `plane9_particles.glsl` into
the local plugin shader root and stdlib respectively, as for the fluid
include. All four are HyperShader sources. Enable Sound and choose an
audio source for Night Spirits, Particle Worm and Fog Lights. No original
Plane9 shaders, meshes or textures included.

The reusable particle graph stores 64 independent position/velocity
pairs in an 8x8 logical atlas on a persistent eighth-resolution RGBA16F
target. Each logical cell is repeated over the target texels, sampled at
its center with point sampling. Output dimensions must be at least 64x64;
smaller targets intentionally skip particle rendering. Each graph frame
integrates velocity, respawns expired particles deterministically, and
adds a bounded splat to a separate persistent quarter-resolution trail
target. An eighth-resolution transient blur adds glow. No CPU simulation
or additional host-side engine. Reset History clears both state and trails.
Idle Emission and Audio Gain at zero prevent new births; Particle Light at
zero stops new trail splats. Existing trails decay rather than disappearing
immediately. Integration and lifetime are frame-based, not FPS invariant.

Night Spirits uses two counter-rotating populations; Particle Worm uses
a moving emitter, per-particle steering and beat response. Bass/treble
combine native bands 0/1 and 6/7 (the host boundaries include 125, 250,
4000 and 8000 Hz). Fog Lights uses paired bands 0/1, 3/4 and 6/7;
Gear Wall is procedural geometry rather than mesh rendering, and its
radial scatter is a screen-space approximation, not physical volumetrics.

Performance limitation: the trail pass gathers all 64 particles per
quarter-resolution pixel. At large resolutions this is a significant
texture-read workload; actual GPU timing, longer lifetime stability and
other graphics backends remain unqualified. This is a fixed-capacity
particle prototype using existing buffers, not a general scalable
instanced/compute particle engine.

The native test checks actual PCM response with the procedural clock
frozen, persistent particle trails after injection is disabled and
clearing after Reset History, plus Gear Wall's light-shaft control.
Original scene parity is unverified and source-informed work remains local.

Final native fourteen-effect regression: all pass. Gear Wall ray-strength
control changes 9,770 pixels. With animation frozen, 220 Hz versus 6 kHz
changes 11,353 pixels for Night Spirits, 11,164 for Particle Worm and
14,666 for Fog Lights. Both particle effects retain visible trails
after splats are disabled, then clear to black after Reset History.
The first Night Spirits frequency check failed when using only the
extreme FFT bands; pairing adjacent bands corrected it.
[Native lighting and particle readbacks](lighting-preview.png).
Final machine-local log: /tmp/hs-plane9-14-final.log.

## Emitter variants and Firewalker (fifth batch)

| File | Scene reference | Implementation |
| --- | --- | --- |
| source.particle_star.effect | [Particle Star](https://www.plane9.com/scenes/fbbw4bhu), CC BY-NC-SA 3.0 | 26 radial emitter phases, outward launch and swirl, low/high band and beat response |
| source.particle_spray.effect | [ParticleSpray](https://www.plane9.com/scenes/felitxdl), CC BY-NC-SA 4.0 | Five time-offset rotating fan emitters, directional launch, gravity-like drift |
| source.blue_particles.effect | [Blue Particles](https://www.plane9.com/scenes/dprcoj2n), CC BY-NC-SA 3.0 | Two drifting fountains, upward launch and blue/cyan particle gradients |
| source.particle_traveler.effect | [Particle Traveler](https://www.plane9.com/scenes/es47gbvm), CC BY-NC-SA 4.0 | Eight radial emitters, outward velocity and persistent luminous streaks |
| source.firewalker.effect | [Firewalker](https://www.plane9.com/scenes/an5apbzj), CC BY-NC-SA 3.0 | Animated 40x25 fire-colored dot lattice with separate bloom |

Scene graphs and private installer previews informed the design. Firewalker
is a cloned dot lattice, not a volumetric fluid flame. The particle effects
share the existing 64-slot simulation, with a new per-effect birth velocity
hook; Night Spirits and Particle Worm retain their old launch formula.
All are source effects; only Particle Star uses audio in this batch.
Copy the updated shared include with the particle effects (the two earlier
particle effects must also be updated together with it).
Particle Traveler is a standalone source adaptation rather than the original
previous-layer composite. These variants are deliberately lower-density
screen-space approximations, not a replacement for the original 3D
instanced particle engine. Blue Particles uses a dark background rather
than the original blue gradient; the preview and scene graphs informed
the palette and emitters, not pixel-identical rendering.
The original materials are not included. All work remains on the local
candidate branch pending distribution and hardware review.

Tests exercise the same native history reset and trail retention contract
for all six particle sources, actual frequency response for Particle Star,
and Firewalker's flame-height control with procedural time frozen.

Native nineteen-effect regression: all pass. Particle Star's 220 Hz
versus 6 kHz change affects 13,949 of 15,360 pixels with time frozen.
All six particle sources retain trail energy after new splats stop,
then reset to black. Firewalker's height control changes 5,602 pixels
at frozen time. [Native emitter and lattice readbacks](emitter-preview.png).
Final machine-local log: /tmp/hs-plane9-19-first.log.

## Recursive tunnels and projected geometry (sixth batch)

| File | Scene reference | Native graph |
| --- | --- | --- |
| source.mirror_tunnel.effect | [Mirror Tunnel](https://www.plane9.com/scenes/ogwnpmoc), CC BY-NC-SA 4.0 | Persistent full-resolution recursive transformed frame; explicit injection, decay, zoom and twist |
| source.music_tunnel.effect | [Music Tunnel](https://www.plane9.com/scenes/yzopz1ba), CC BY-NC-SA 4.0 | Half-resolution spectrum history, half-resolution square perspective tunnel and quarter-resolution bloom |
| source.toon_knot.effect | [ToonKnot](https://www.plane9.com/scenes/fzgsj5oz), CC BY-NC-SA 4.0 | Half-resolution projection of an independently parameterized (2,5) torus knot; 96 segments with front-depth selection, cel shading and outlines |
| source.cube_waves.effect | [Cube waves](https://www.plane9.com/scenes/d1kfabfb), CC BY-NC-SA 3.0 | Full-resolution shaded cube-like glyph lattice, radial wave displacement and quarter-resolution bloom |
| source.electrosphere.effect | [ElectroSphere](https://www.plane9.com/scenes/wdqeafux), CC BY-NC-SA 4.0 | Full-resolution animated procedural lightning arcs and secondary branches with quarter-resolution bloom |

All five are native source effects with no additional assets. Source
previews and original node types informed these independent implementations.
Mirror Tunnel is recursive image feedback rather than a scene of actual
reflective 3D objects. Frame Injection zero prevents new frames from entering
the recursive field; Reset History clears it. Music Tunnel uses the eight
measured native audio bands and frame-based history rather than a full
spectrum mesh. Enable Sound and select an OBS audio source.
Toon Knot is a projected analytic tube, not a true mesh with a perspective
camera or exact surface normals; it uses segment depth at crossings.
Cube Waves uses projected-style glyphs instead of cloned 3D cube meshes.
ElectroSphere is a 2D procedural arc network rather than 3D lightning;
branch origins are approximate and arcs are not a physical discharge simulation.

The new tests check actual mirror-history retention and clearing with
injection disabled, native PCM frequency response for Music Tunnel,
and frozen-time controls for knot radius, cube displacement, and
secondary lightning branch intensity. Performance, transparent output
(where applicable), other graphics backends, long-duration history and
exact visual parity remain unqualified. Source-informed effects remain
local pending individual licensing review.

Native 24-effect regression: all pass. Mirror Tunnel retained 574,177
summed RGB signal units with injection off and reset to black. Music
Tunnel changed 8,463 of 15,360 pixels between 220 Hz and 6 kHz with the
animation clock frozen. Frozen-time controls changed 3,833 pixels
(Toon Knot radius), 10,920 (Cube Waves amplitude), and 4,926
(ElectroSphere branching). [Native tunnel and geometry readbacks](tunnel-geometry-preview.png).
Final machine-local log: /tmp/hs-plane9-24.log.

## Fractal, embossed tunnel and reactive surfaces (seventh batch)

| File | Scene reference | Native graph |
| --- | --- | --- |
| source.fractal_sponge.effect | [FractalSponge](https://www.plane9.com/scenes/ubu2keqm), CC BY-NC-SA 3.0 | Half-resolution ray-marched recursive cross-carved box and perforated sphere shell, finite-difference normals |
| source.relief_tunnel.effect | [ReliefTunnel](https://www.plane9.com/scenes/wadrdvvy), CC BY-NC-SA 4.0 | Procedural cylindrical relief and six angular ribs; finite-difference lighting and bloom |
| source.music_waves.effect | [Music Waves](https://www.plane9.com/scenes/egtabdsr), CC BY-NC-SA 4.0 | Eight-band native spectrum history, 36 projected concentric rings and bloom |
| source.sphere_beat.effect | [Sphere Beat](https://www.plane9.com/scenes/zngd4rwfdr), CC BY-NC-SA 4.0 | Persistent angular spectrum energy, spherical projection with surface sparks and bloom |
| source.wave_machine.effect | [Wave Machine](https://www.plane9.com/scenes/pazdyeaa), CC BY-NC-SA 4.0 | Quarter-resolution damped wave height/velocity state, rocking framed surface, lit water and procedural foam |

These are original analytic approximations informed by the private source
graphs and previews. Fractal Sponge uses three recursive cross-carving
levels and a bounded 90-step ray march, not Plane9's original fractal
formula. Relief Tunnel uses procedural relief instead of original textures
or an actual cylinder mesh. Music Waves and Sphere Beat use measured
native bands rather than the original full sound textures; both are
standalone source effects rather than PreviousLayer composites. Enable
Sound and select an OBS audio source. Sphere Beat is a surface-lighting
simulation, not a true instanced particle physics system. Wave Machine
solves a damped height field rather than a free-surface fluid with
individual droplets; foam is procedural. Its rocking forces act on the
state and its projection; setting Rocking Force to zero stops new
forcing. State Diagnostic shows absolute height (red) and velocity (green).
Reset History clears that state.

The new effects reuse the host's ordered render graph; no changes to
the plugin binary, no original assets or code included. All remain local.
Full hardware timing, long-duration stability and visual parity are
unqualified. The bounded ray marcher and 36-ring gather deserve physical
GPU timing at target resolutions.

For a faster focused regression, set HS_PLANE9_ONLY to a comma-separated
list of exact effect stems. Unset it for the full catalog; the receipt
reports the number of tested effects and rejects an empty result.

Final focused native five-effect regression: all pass. Fractal carving
changes 3,916 pixels and relief depth changes 5,468 pixels with time
frozen. Music Waves changes 2,205 pixels between 220 Hz and 6 kHz;
Sphere Beat changes 994 (up from an initial marginal 102-pixel result
after mapping the full spectrum onto its visible hemisphere). Wave
Machine retains 2,056,849 summed RGB diagnostic units with forcing off,
then resets to zero. The earlier missing pass declarations were fixed
and the revised graphs compiled. The previous 24 effects were verified
at commit 8cdd288; the entire 29-effect regression was not rerun in this
batch. [Native surface and fractal readbacks](surface-preview.png).
Machine-local test log: /tmp/hs-plane9-29-final.log.

## Information, wire geometry and spectrum scanning (eighth batch)

| File | Scene reference | Native graph |
| --- | --- | --- |
| source.information_flow.effect | [Information Flow](https://www.plane9.com/scenes/qffym8fl), CC BY-NC-SA 3.0 | Full-resolution packet lattice with persistent max-decay afterglow and bloom |
| source.spider_web.effect | [In a spiders web](https://www.plane9.com/scenes/j4eibwncdg), CC BY-NC-SA 4.0 | Intersecting analytic strands with traveling pulses and bloom |
| source.defense_grid.effect | [Defense grid](https://www.plane9.com/scenes/02uoxmif6s), CC BY-NC-SA 4.0 | Native eight-band energy modulates projected vertical beams |
| source.wormhole.effect | [Wormhole](https://www.plane9.com/scenes/ay9ydeaoxf), CC BY-NC-SA 4.0 | 28 rotating wire squares with depth-like scale and additive glow |
| source.sound_wire.effect | [Sound Along A Wire](https://www.plane9.com/scenes/lz9ms9jm), CC BY-NC-SA 3.0 | Persistent measured band history, eight modulated analytic wave paths and glow |
| source.spectrum_radar.effect | [Spectrum Radar](https://www.plane9.com/scenes/hgga08ma), CC BY-NC-SA 3.0 | Persistent polar band-energy storage, rotating sweep, projected disc and bloom |

All are standalone sources, independently implemented from scene graph and
preview references. No original shader text or art assets included.
Defense Grid, Sound Along a Wire and Spectrum Radar require Sound enabled
and an OBS audio source selected for measured modulation. Wire paths are
modulated by band energies, not literal PCM waveform traces. Wormhole
and Spider Web are projected analytic lines rather than mesh instancing.
Radar history decays per graph frame; the sweep follows animation time.
The initial radar implementation used a frame counter for sweep position,
which confounded the frozen-time audio test; changing to animation time
allowed a controlled comparison. Native focused regression: six of six
passed, plus the revised radar passed separately. Frozen-time frequency
switch pixel deltas: Defense Grid 4,523; Sound Along a Wire 3,217;
revised Spectrum Radar 828. Density/strand/twist controls changed
5,649 / 7,033 / 11,503 pixels. Earlier 29 effects were not rerun this round.
Actual physical GPU performance, long-session stability and exact visual
parity remain unqualified. [Native wire readbacks](wires-preview.png).
Machine-local logs: /tmp/hs-plane9-35.log, /tmp/hs-plane9-radar-final.log.

Transition continuation: the existing native hypershader_transition
callback binds A/B to hs_input0/hs_input1 and OBS progress to
hs_transition_progress. It runs Draw, not the ordered source/filter
graph scheduler. Reuse that single-pass route first and the existing
verify-global-transition-compositor.cpp / verify-warp-dither-transition.cpp
test infrastructure. Check exact A/B endpoints and intermediate pixels.
Do not treat an animated source or a filter as a native transition.

## Native A/B transitions (first batch)

| File stem (transition.plane9_*) | Original scene reference | Independent implementation |
| --- | --- | --- |
| burn | [Burn](https://www.plane9.com/scenes/bidxtzix) | Multiscale noise front and hot edge |
| shatter | [Shatter](https://www.plane9.com/scenes/zzhjb4ol) | Inverse-raster triangular fragments with depth ordering |
| cube_switch | [Cube Switch](https://www.plane9.com/scenes/yt9qyng2) | Projected adjoining cube faces |
| swirl_grid | [Swirl Grid](https://www.plane9.com/scenes/5mna9drx) | Staggered rotating grid cells |
| water | [Water](https://www.plane9.com/scenes/3jmknq82) | Distorted moving water boundary |
| shockwave | [Shockwave](https://www.plane9.com/scenes/mwwkkl55) | Radial refraction and reveal |
| crumble | [Crumble](https://www.plane9.com/scenes/854ulquz) | Staggered collapsing tile raster |
| cylinder | [Cylinder](https://www.plane9.com/scenes/g6lty82e) | Analytic cylindrical rolling edge |
| banded_swirl | [Banded Swirl](https://www.plane9.com/scenes/di9raybi) | Alternating concentric twist bands |
| pixelate | [Pixelate](https://www.plane9.com/scenes/tw1jkkow) | Variable-resolution mosaic exchange |

All ten originals carry CC BY-NC-SA 3.0 in the extracted scene packages.
The recreations are independently authored, not translations of the
original code. Source graph structure informed the visual approach;
these are approximations, not license-cleared distribution assets.
They remain local pending individual rights review.

These are native OBS transition resources, using hs_input0, hs_input1,
hs_transition_progress and a single Draw technique. No feedback graph
or host renderer modification is required. Copy selected .effect files
to the local plugin data/shaders/root directory, then add a HyperShader
transition in OBS and select the desired shader. Duration is controlled
by OBS. All 39 now expose effect-specific Strength and Timing Bias controls; see
the full catalog below. Cube Switch and Cylinder
are projected approximations, not actual scene-textured 3D meshes.
Shatter and Crumble are bounded inverse-raster gathers, not rigid-body
physics. Burn uses an analytic hot edge rather than a separate bloom
pass. Water is procedural refraction, not a simulated fluid.

Native test:
```sh
scripts/verify-plane9-transitions.sh /path/to/staged/hypershader.so /path/to/staged/data
```
Set HS_PLANE9_ONLY to one transition stem (e.g. burn) for focused testing,
HS_PLANE9_LOG to retain the log, HS_PLANE9_PREVIEW_DIR to an existing
directory to retain PPM images. The actual libobs transition receives two
different opaque 160x96 test sources. The probe waits for shader loading
before starting manual transition, checks the actual progress clock and
compile receipt, then samples progress .000001, .25, .50, .75, .999999.
The near-endpoint values keep the transition path active and invoke the
shader's explicit endpoint guards. Both endpoints must match the fixture
RGBA bytes exactly; intermediate frames must differ from A, B, ordinary
crossfade and every other midpoint. Motion and opaque coverage must pass.
All ten passed on the staged native module using Mesa software OpenGL.
The first test run compiled all shaders but did not advance the manual
clock; correcting the harness and setting zero manual torque resolved
that issue. No host code changed. The previous 35 source/filter effects
were not rerun. Automatic timing, live OBS UI, audio mixing, transparent
inputs, HDR, hardware performance and original visual parity remain open.

[Actual rendered transition frames at 25%, 50%, 75%](transition-preview.png).
Machine-local receipt: /tmp/hs-plane9-transition-final.log.

## Complete named transition collection

The installer contains 39 named transition scene packages, excluding the
generic editor template and two transition demonstration scenes. The local
collection includes one independent implementation for each named package.
[Catalog and original scene provenance](transition-catalog.json).

Every effect has a primary effect-specific slider (internal key strength,
range 0.25–1.75, default 1.0) and Timing Bias (curve, -1 to +1, default 0).
Timing Bias advances or delays the effect at the same OBS-controlled duration;
it does not alter the endpoints. Crossfade also exposes Blend Bias.
The manual native test holds progress fixed while changing each control
and checks both property presence/defaults and actual rendered pixels.

| Transition | Primary control | Design |
| --- | --- | --- |
| [Banded Swirl](https://www.plane9.com/scenes/di9raybi) | Twist Amount | Concentric angular bands unwind from one scene into the other. |
| [Bars](https://www.plane9.com/scenes/7fuqpuiz) | Slat Depth | Slatted horizontal 3D-style rotation with staggered timings |
| [Blinds](https://www.plane9.com/scenes/nercczfi) | Slat Count Scale | Horizontal shutters revealing the incoming scene |
| [Block](https://www.plane9.com/scenes/5bt3lbnx) | Block Density | Randomly staggered rectangular block replacement |
| [Burn](https://www.plane9.com/scenes/bidxtzix) | Burn Scale | Irregular advancing burn front with a heated edge. |
| [Circle Reveal](https://www.plane9.com/scenes/pzaeeigx) | Feather Width | Expanding circular reveal |
| [Circle Stretch](https://www.plane9.com/scenes/xmtx1arg) | Stretch Amount | Radial stretching along a traveling ring |
| [Clock Swipe](https://www.plane9.com/scenes/r2i3ube592) | Sweep Feather | Rotating angular sweep |
| [Close Horizontal](https://www.plane9.com/scenes/l9r07onsnj) | Edge Squeeze | Outgoing image closes horizontally toward the center |
| [Column](https://www.plane9.com/scenes/mqk2yk23) | Column Count Scale | Staggered flipping vertical scene columns |
| [Crossfade](https://www.plane9.com/scenes/uwqlewv0) | Blend Bias | Clean scene crossfade with adjustable blend timing |
| [Crumble](https://www.plane9.com/scenes/854ulquz) | Distortion Amount | Turbulent folds warp both scenes during their exchange. |
| [Cube Switch](https://www.plane9.com/scenes/yt9qyng2) | Perspective Depth | Two adjoining projected cube faces rotate between scenes. |
| [Cube](https://www.plane9.com/scenes/kllohj1z) | Perspective Depth | Perspective-like horizontal rotating cube with surrounding dark space |
| [Cylinder](https://www.plane9.com/scenes/g6lty82e) | Cylinder Radius | Rolling cylindrical scene surface with curved shading and incoming reveal. |
| [Dissolve](https://www.plane9.com/scenes/j0f9kzcp) | Grain Scale | Fine randomized scene replacement |
| [Dropfade](https://www.plane9.com/scenes/jgw2yfqh) | Drop Distance | Outgoing image sinks in uneven columns while the next scene fades in. |
| [Erode](https://www.plane9.com/scenes/utcdapnj) | Erosion Scale | Jagged multiscale erosion reveals the next image |
| [Explode](https://www.plane9.com/scenes/6zfie3d1) | Explosion Spread | Block fragments fly outward revealing incoming image |
| [Line Reveal](https://www.plane9.com/scenes/suf4oymw) | Row Count Scale | Horizontal rows progressively reveal from alternating sides |
| [Lines](https://www.plane9.com/scenes/aidhodpy) | Line Density | Rows of fine randomly staggered horizontal lines replace the outgoing scene. |
| [Pixelate](https://www.plane9.com/scenes/tw1jkkow) | Pixel Size | Scene exchange through coarse mosaic sampling that resolves to full detail. |
| [Pour](https://www.plane9.com/scenes/9zmk6alt) | Flow Amount | Incoming scene pours downward with wavy flowing boundary |
| [Radial Blur](https://www.plane9.com/scenes/i82xzvk4) | Blur Distance | Zoom blur through the scene exchange |
| [Random Circle](https://www.plane9.com/scenes/bj4jr7mb) | Circle Density | Staggered circles expand from randomized cell centers |
| [Ripple](https://www.plane9.com/scenes/efpe1wbw) | Ripple Amplitude | Radial concentric ripples distort the scenes during a fade |
| [Rotate](https://www.plane9.com/scenes/e8klft1f) | Rotation Angle | Outgoing and incoming images rotate and shrink through dark space |
| [Shatter](https://www.plane9.com/scenes/zzhjb4ol) | Fragment Spread | Outgoing scene breaks into moving triangular fragments revealing the incoming scene. |
| [Shockwave](https://www.plane9.com/scenes/mwwkkl55) | Front Roughness | Horizontal luminous shock front expands outward from the center. |
| [Shrink](https://www.plane9.com/scenes/hgqlc68l) | Shrink Curve | Outgoing scene shrinks toward center above incoming scene |
| [Slide In](https://www.plane9.com/scenes/q7dpukvs) | Edge Softness | Incoming scene slides in with a slightly softened moving edge |
| [Smooth Swirl Grid](https://www.plane9.com/scenes/6egf08ew) | Vortex Strength | Smoothly blended local vortex grid |
| [Swirl Grid](https://www.plane9.com/scenes/5mna9drx) | Twist Amount | Individual grid cells rotate and exchange the two scenes. |
| [Swirl](https://www.plane9.com/scenes/hycjsqym) | Twist Amount | Whole-frame radial twist through scene exchange |
| [Thrown Shard](https://www.plane9.com/scenes/aqerl1n3) | Throw Distance | Large staggered strips shear and fly away |
| [Turn](https://www.plane9.com/scenes/0dvlfzls) | Card Count Scale | Grid of independently hinged cards flips from A to B |
| [TV Off](https://www.plane9.com/scenes/omuwzc1l) | Scanline Width | CRT image collapses into a bright scanline then opens to the new scene |
| [Water](https://www.plane9.com/scenes/3jmknq82) | Refraction Amount | Turbulent refraction distorts the outgoing scene as it fades. |
| [Wave](https://www.plane9.com/scenes/gjjttaes) | Wave Strength | Traveling horizontal wave distortion and scene exchange |

Source review prompted revisions to Crumble (turbulent folded distortion,
not falling tiles), Shockwave (horizontal luminous front instead of radial
ring), Water (outgoing scene refraction and fade), Dropfade (uneven vertical
drop) and Lines (random horizontal line replacement). The first complete
test caught Turn's underlay alpha bug; darkening now affects RGB only.
These remain original approximations, including screen-space interpretations
of mesh-based scenes. All 39 are single-pass Draw resources, not ordered
multipass transition graphs. No original shader code or assets are included.

Final full native transition regression: **39/39 passed**, including
byte-identical opaque endpoints, distinct intermediate images (Crossfade
deliberately equals the ordinary blend), and all 78 slider effects at
fixed transition time. All midpoints retain opaque alpha for opaque
inputs. See [actual 117 rendered frames](transition-catalog-preview.png)
and [per-effect native test receipt](transition-test-receipt.json).
Test log: /tmp/hs-plane9-39-final.log. No changes to the 35 advanced
source/filter effects; those were not rerun. Automatic/live UI timing,
transparent inputs, audio mixing, HDR and physical GPU timing remain
unqualified. No install or push; local candidate branch only.
