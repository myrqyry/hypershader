# VFX Lab — independently authored scene transitions

Open Scene Transitions > hypershader Transition > Category > Vfx Lab.
The seven stateless effects consume the live A/B textures and OBS transition
progress. They require neither Unreal Engine nor downloaded Fab assets.
The references below document visual goals; algorithms are our own
reconstructions, not claims about the publishers' source code.

| Native effect | Public reference and evidence | Independent mechanism |
|---|---|---|
| Rift Portal | [Portal Travel](https://www.fab.com/listings/53558156-9008-4478-a6df-f2f423b0f045), gallery: glowing circular aperture, swirling interior, perimeter debris | Aspect-correct radial SDF, expanding radius, interior twirl, radial ripple, chromatic fringe, emissive rim and procedural motes |
| Hyperspace | [Hyperspace Pro](https://www.fab.com/listings/e64eae40-7d01-442c-974e-9b43ef0da1c2), gallery: dark central vanishing point, starfield; publisher describes entry/cruise/exit | Independently offset log-polar star lanes, streak lengths, scene radial warp and separate entry/exit duration |
| Ember Erosion | [Dissolve & Disintegration FX](https://www.fab.com/listings/56324559-2489-4a71-b2cc-10d6f57da165), gallery: recognizable silhouette with detached material; [Niagara tutorial](https://dev.epicgames.com/community/learning/tutorials/19K4K/unreal-engine-dissolve-fx-in-ue4-niagara-tutorial) | Three-octave erosion field, directional bias, moving threshold and localized colored edge energy. This is the mask/front portion only, not emitted secondary matter. |
| Contour Scanner | [Ultimate Scan Effects and Screen Effects](https://www.fab.com/listings/446dea06-546a-4ffc-8252-b709a623c1f5), publisher describes scanning and highlighting | Directional/radial sweep, localized bands, incoming-image luma gradient and fading technical grid; no semantic or depth detection |
| Prism Fracture | [Random Screen Shatter](https://www.fab.com/listings/195ed931-4575-4933-8a82-8f155714da5e), [publisher's documentation](https://market.jinou.ovh/documentation/show?id=47): captured screen slices, delayed crack, shine, independent linear/angular impulses and damping | Sixteen deterministically jittered Voronoi sites; crack-distance band, independent inverse transforms and optional closed 3D Voronoi prisms with near-depth selection. Directed impulse, turbulence and analytic floor rebound supplement spin, gravity and damping. Samples live A rather than capturing a frozen screen. |
| Spatial Gallery | [Spatial Studio](spatial-studio.md) | Two live A/B panels, perspective camera dolly, independently angled displays, procedural gallery floor and depth-sorted reflections, deterministic progress. |
| Ember Disintegration | [Dissolve & Disintegration FX](https://www.fab.com/listings/56324559-2489-4a71-b2cc-10d6f57da165), detached material in gallery | Shared erosion field, persistent boundary-crossing birth records with sampled scene color, reduced-resolution debris rendering; see [transition graphs](TRANSITION-GRAPHS.md). |
| Voronoi Assembly | [Voronoi Assembly filter](voronoi-assembly.md) | 48 original radial convex panels, staggered edge-on turnover, independent scatter and depth ordering, live A/B textures and exact endpoints. Stateless analytic projection; no fixed data-pass dependency. |
| Organic Dissolve | [TuringPatterns](https://github.com/pmontalb/TuringPatterns) | Persistent Gray–Scott reaction-diffusion field with monotonic reveal coverage, three chemistries and optional frontier glow; see [transition graphs](TRANSITION-GRAPHS.md). |

The seven stateless presets use strength and timing bias plus effect-specific geometry,
motion and color controls. Progress endpoints return the respective input
directly. Aspect correction uses pixel-space metric. Effect light is
weighted by coverage; input alpha is retained/interpolated, and shard
compositing uses coverage. The current transition host is not qualified
for HDR or partially transparent inputs by these tests. The stateless presets need no wall-clock
animation or frame history. Ember Disintegration retains bounded GPU
birth records; neither path needs CPU readback or a new graphics backend. The fracture and Voronoi Assembly have bounded but comparatively expensive
per-fragment loops; their 16 and 48 cells are interim designs, not a substitute
for a high-count batched geometry path.

## Prism Fracture: solid shards

Select **VFX: Prism Fracture**. Existing flat presets retain their original
defaults. For a volumetric starting look, set 3D tumble to 1.3 and shard
thickness to 0.04 (fraction of canvas height). Directional impulse X/Y,
turbulence and floor rebound default to zero. A positive Y impulse points
down. The original scatter, spin, gravity, shrink, damping, timing, seed,
center, crack and fade controls are unchanged.

Inspired by [Niagara Destruction Driver](https://github.com/eanticev/niagara-destruction-driver)
and its independent fragment transforms. No Unreal code or assets are
imported. This is the existing analytic OBS pixel-shader lane, not a
persistent GPU physics simulation: the camera ray is clipped against the
front/back slab, screen bounds and the 15 other Voronoi half-planes for
each candidate shard. The visible nearest prism receives live scene
color with front/side shading. Work is bounded to sixteen shards and
requires no extra pass, CPU readback, state texture or new dependency.
The zero-tilt/zero-thickness path retains the original compositing.
Floor rebound reflects center overshoot at a normalized floor (not
collision between fragments); turbulence is a deterministic function
of progress. The transition can be scrubbed in either direction.

The solid path is qualified for opaque SDR inputs, not full multilayer
translucent sorting. It remains orthographic, with no perspective,
runtime fracture generation, per-fragment collision, frozen capture,
audio/depth coupling or 1080p timing qualification.

## Voronoi Assembly

Select **VFX: Voronoi Assembly** for a radial mosaic scene change.
Tiles lift, scatter, turn edge-on and return to the plane, switching
from outgoing to incoming scene imagery at the edge-on point. The
background crossfades where there is no panel. This is a two-sided
panel illusion (not a full 3D prism transition or a frozen scene
capture). Ring stagger, scatter, flip direction, tile separation,
mosaic scale, edge shading, strength and timing bias are editable.
Set flip direction to -1 or 1 to reverse the depth tilt. The endpoint
envelope eliminates seams from the panel overlay, returning the
original live texture exactly at progress <=0.001 or >=0.999.

The same deterministic first-party 48-cell geometry generator produces
the filter and transition effects. The transition uses an analytic
orthographic inverse transform, convex half-plane membership, local
edge smoothing and nearest-depth selection. Its 48-cell loop is
bounded but not the filter's GPU-binned renderer. There is no frame
history, so repeated progress and backward seeks are reproducible.
The focused native probe checks live A/B endpoints, near-endpoints,
catalog discovery, interior motion, repeatability and control response.
Linux software landscape and portrait, plus NVIDIA landscape, passed.
Full-HD timing, HDR and translucent scene behavior remain unqualified.

## Verification

```sh
scripts/verify-vfx-lab.sh /path/to/hypershader.so /path/to/data
HS_TFX_ONLY=voronoi_assembly HS_TFX_HARDWARE=1 scripts/verify-vfx-lab.sh /path/to/hypershader.so /path/to/data
HS_TFX_WIDTH=96 HS_TFX_HEIGHT=160 scripts/verify-vfx-lab.sh /path/to/hypershader.so /path/to/data
scripts/verify-transitionfx.sh /path/to/hypershader.so /path/to/data
scripts/verify-transition-graph.sh /path/to/hypershader.so /path/to/data
scripts/verify-transition-particles.sh /path/to/hypershader.so /path/to/data
scripts/verify-organic-transition.sh /path/to/hypershader.so /path/to/data
```

The real libobs probe checks byte-identical endpoints on two opaque
patterned fixtures, interior frames, distinct midpoints, native controls
and catalog discovery, repeatability after seeking, portal radii and
scene reveal, star stretch, localized edge, both scan modes and rigid
fracture's crack phase, revealed area and seed variation. Spatial Gallery additionally checks projected source samples, the room gap, localized floor reflection, tilt, and near-endpoint color/alpha continuity. Tests run
software OpenGL on Linux. Test dimensions include 160x96, 96x160,
216x96 and 128x96. Voronoi Assembly also passed its focused NVIDIA OpenGL correctness probe; GPU timing and other platforms are unmeasured. The dedicated stateful probes additionally verify birth-time color retention, exact endpoints, held-progress parity, seek/reset, reversed ownership, budget fallback/recovery and zero-debris parity.

## Continuation from the reference research

The [persistent transition graph lane](TRANSITION-GRAPHS.md) now supports explicitly opted-in SDR named passes. One stateful VFX Lab effect, Ember Disintegration, captures source color at the shared erosion threshold and renders up to 64 persistent debris slots. Organic Dissolve adds a retained chemical reveal field. Particle Studio’s general-purpose filter recipe is still filter-only.

- The shared erosion field, previous-progress contract, reset/seek behavior and detached source-colored particles are implemented in Ember Disintegration. Generalize the emission surface to additional portal/scan/subject masks next.
- Qualify batched GPU sprites and shards (target 64+ shards and 1k+
  particles), then improve fracture count, frozen-frame ownership and
  source-color disintegration. Target budgets from the research are
  goals, not measurements: simple effects under 0.5 ms, batched fracture
  under 1 ms, 4k particles under 2 ms at 1080p60.
- [Ultra Afterimage VFX](https://www.fab.com/listings/7ebf6b8b-d0a0-4da0-b95d-3b9411101e46):
  gallery shows spaced decaying silhouettes. The native [Temporal Ghosts
  filter](TEMPORAL-GHOSTS.md) now supplies four spaced captures, decay,
  tint and optional capture-time Sight matte. Luma-key and missing-matte
  fallback are qualified. Flow advection, positive Sight integration
  and stateful A/B transitions remain follow-ons.
- [Niagara Morphing Examples](https://www.fab.com/listings/b0b70eba-c8a8-4acd-b5d0-34a9d5b99658):
  gallery shows dense particle shape with streaks. Explore two-mask
  stratified sampling and space-filling-curve correspondence, with
  deterministic scatter and convergence; requires transition-aware
  particle rendering and optional dual Sight routing.
- [Warp Effect](https://www.fab.com/listings/b6b5e9d3-2b1b-42a7-8d02-7182693be9a2):
  generalize twirl, pinch and displacement into reusable authoring
  primitives. [Wormhole Time Warp](https://www.fab.com/listings/4b249fd6-3122-411d-adb6-194ae1078759)
  and [Niagara Metamorphoses](https://www.fab.com/listings/057aecf4-d444-4a9b-8438-62e44efbc6b2)
  provide additional visual references for layered turbulence and tunnels.

No vendor implementation, textures or media are included. Fab
[license](https://www.fab.com/eula) does not confer a blanket right to
redistribute marketplace assets as standalone shader packs. Public
technical references are for technique study only; imported code, if
chosen later, needs separate license and provenance review.
