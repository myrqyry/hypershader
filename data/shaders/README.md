# Included native shaders

See [shader authoring](SHADERS.md) and [OBS syntax](OBS_SHADER_SYNTAX.md).

- `audio_demo.effect`
- `filter.afterimage_press.effect`
- `filter.baked_etched_glass.effect` — immutable FP16 procedural etching, live video refraction and animated lighting
- `filter.channel_shuffle.effect` — independent RGB channel routing, constants and luminance; retains alpha
- `filter.contact_filaments.effect`
- `filter.corner_pin.effect` — four-corner perspective projection with transparent exterior
- `filter.spatial_studio.effect` — free/orbit camera with optional timed or musical A/B path, up to four depth-sorted curved live panels, procedural room or Texture Input 0 panorama/cubemap atlas, rounded edges, lighting, shadows, Sight depth relief/parallax, transparent environments and audio motion; see [Spatial Studio](../../docs/spatial-studio.md)
- `filter.despill.effect` — green/blue screen color suppression
- `filter.face_mesh_wireframe.effect`
- `filter.hdr_scope.effect` — native HDR false-color luminance and range warnings for opaque matching-space input
- `filter.hue_correct.effect` — feathered hue-selective hue, saturation and brightness adjustment
- `filter.ink_currents.effect`
- `filter.layered_material_sphere.effect` — PBR source-albedo sphere with independently adjustable gradient, grain and Fresnel rim; [material layers](../../docs/PIPELINE-AUTHORING.md#ordered-sdr-material-layers)
- `filter.liquid_light.effect`
- `filter.sight_background_defocus.effect` — matte-guided background blur that preserves foreground detail and source alpha.
- `filter.living_field.effect` — five persistent organic materials with optional source, audio and Sight excitation; see [Living Field](../../docs/living-field.md)
- `filter.matte_monitor.effect` — grayscale RGB/alpha/luminance channel inspection; optional opaque diagnostic mode
- `filter.pattern_studio.effect` — three soft color-keyed procedural/live materials, shading, alpha preservation and animated tiling; see [Pattern Studio](../../docs/pattern-studio.md)
- `filter.pattern_studio_living.effect` — three independent persistent organic material slots; see [Pattern Studio](../../docs/pattern-studio.md)
- `filter.pixel_art.effect` — Detail Pixel Art: contrast-aware outline shaping and packed block reduction, 4–16 pixel cells, optional color-level quantization and alpha-preserving effect mix; live-video approximation inspired by PixelOE, not numerical parity.
- `filter.reactive_sprite.effect`
- `filter.ripple_glass.effect`
- `filter.sight_depth_glass.effect`
- `filter.sight_flow_echo.effect`
- `filter.sight_flow_sparks.effect`
- `filter.sight_flow_warp.effect`
- `filter.sight_hand_highlights.effect`
- `filter.sight_hand_ripples.effect`
- `filter.sight_motion_pulse.effect`
- `filter.sight_presence_wash.effect` — optional full-frame color wash driven by shared Micro Person Presence scores
- `filter.sight_relight.effect` — single-pass relative-depth lighting, contact shadows, ambient occlusion, local colour bounce and optional screen-space reflections; [setup and controls](../../docs/sight-relighting.md)
- `filter.sight_temporal_reflections.effect` — separate two-pass persistent reflection graph, confidence-gated history, linked motion and certified contradiction veto; [setup and quality budgets](../../docs/sight-relighting.md#optional-temporal-reflection-graph)
- `filter.sight_baked_pbr.effect` — local packed PBR atlas, semantic category routing, depth, matte and persistent coordinates; Texture Input 0
- `filter.sight_semantic_materials.effect` — three simultaneous category-specific materials (nine styles) with depth, matte, flow and optional persistent coordinate transport
- `filter.sight_semantic_prism.effect` — category-selective duotone, mosaic and solid treatments
- `filter.sight_subject_frame.effect`
- `filter.sight_text_scramble.effect`
- `filter.topographic_etch.effect`
- `filter.vidicon_afterglow.effect`
- `filter.voronoi_assembly.effect` — finite radial 3D mosaic, baked full-float geometry, compact poses, separate spatial masks, live source materials and optional four-sample antialiasing; see [Voronoi Assembly](../../docs/voronoi-assembly.md)
- `ink_reaction_buffers.effect`
- `optical_halation.effect` — source-highlight diffusion and controllable 4/6/8-ray aperture diffraction; [controls and verification](OPTICAL_HALATION.md)
- `pframe_drift.effect`
- `playground.effect`
- `examples/shaders/shaderfilter_demo.effect` *(moved to examples)*
- `source.audio_spectrum_orbit.effect`
- `source.brass_register.effect`
- `source.lookdev_splat_bokeh.effect` — layered optical splats with shaped apertures, depth-of-field, glass catchlights and deterministic sampling; [Lookdev](../../docs/lookdev.md)
- `source.noise_atelier.effect` — 3D/4D fractal, ridged and cellular fields with domain warping, seed offset, editable palette and optional baked texture input
- `source.paper_tide.effect`
- `source.phosphor_scope.effect`
- `source.reactive_sprite.effect`
- `source.spectral_garden.effect`
- `source.spectral_strata.effect`
- `template.effect`
- `warp_tape.effect`

## Astral Optics

Three generators and three live video filters inspired by luminous particle
manifolds, cardiac shells and armillary optics. Native single-pass effects,
without external textures, a browser, or a separate shader runtime.
See [Astral Optics](../../docs/astral-optics.md) for controls, recipes and
qualification limits.

## Book of Shapes

Three archival plotter-style generators and three signal-driven live video
filters inspired by minimal geometric drafting rules: gravitational lensing
lattices, quarter-arc Truchet weaves, stacked bell-envelope pulsar ridges,
anisotropic hatch cells, contrast-reactive lens grids and tangent-field flow
engraving. Native single-pass effects without external textures.
See [Book of Shapes](../../docs/book-of-shapes.md) for controls, recipes and
qualification limits.

## Cloud Lab

Three volumetric atmospheric generators and three signal-driven live video
filters inspired by real-time cloud tomography and non-fluid-solver airflow:
Section Z ellipsoid slicing, rotating mesocyclone standing waves, stacked
Beer-Lambert transmittance slabs, crepuscular sun-gate shafts, anisotropic
shear/erosion drift and iso-density luminance scanning. Native single-pass
effects without external textures. See [Cloud Lab](../../docs/cloud-lab.md) for
controls, recipes and qualification limits.

## Material Studies

Three procedural material generators and three live-video surface filters
inspired by physical material studies: capillary wave pools, crazed celadon
glaze with gold kintsugi seams, banded agate geodes with druzy quartz, chipped
enamel with V-cut engraving, capillary meniscus droplet refraction and woven
micro-fibre textiles. Native single-pass effects without external textures.
See [Material Studies](../../docs/material-studies.md) for controls, recipes
and qualification limits.

## BX3D Codec

Three 8-bit 3D tile-codec generators and three signal-driven live video filters
inspired by the BX3D Engine for NES: universal 8×8 gradient tile codebooks with
32-view orbits, torchlit Breathing Earth caverns with per-tile MMC5 banks,
sixteen-scale ridge-occluded sprites, live MMC5 gradient tile encoding, 32-view
quantized parallax relief and adaptive 8×8/4×4 Cinepak vector-tile compression.
Native single-pass effects without external textures. See
[BX3D Codec](../../docs/bx3d-codec.md) for controls, recipes and qualification
limits.

## BX Video 1

Three PPU/ROM-architecture generators and three signal-driven live video
filters inspired by BX Foundry's BX Video 1 NES FMV converter: universal 8×8
gradient tile atlases, 1.25 MiB MMC5 ROM bank strata, Breathing Earth
isometric 2bpp topography, live 4-quadrant BX Video 1 gradient encoding,
edge-driven MMC5/MMC3 attribute lensing and 1-bit DPCM scanline delta
modulation. Native single-pass effects without external textures. See
[BX Video 1](../../docs/bx-video-1.md) for controls, recipes and qualification
limits.

## Christmas Simulator 3D

Three diorama and railway sources and three warm-holiday video filters
inspired by BX Foundry's Christmas Simulator 3D: orbital toy-train telemetry,
catadioptric bauble optics, six-biome vertical snowglobe parallax,
incandescent Vogel-disk halation, miniature tilt-shift with cab-speed drag
and frost-crystal thermal melt. Native single-pass effects without external
textures. See [Christmas Simulator 3D](../../docs/christmas-simulator-3d.md)
for controls, recipes and qualification limits.

## Infinite Gallery

Two corridor/interference sources (**Frenet Corridor Raymarcher**, **Counter-Rotating Moiré Field**) and two signal-driven video filters (**Horizon Floor-Reflection & Edge-Halo**, **24fps Kinetic Flux & Moiré Refractor**) inspired by Infinite Gallery (`IG-2026 / ROLL_MEDIA_GALLERY`). Native single-pass effects without external textures. See [Infinite Gallery](../../docs/infinite-gallery.md).

## TransitionFX collection

33 independently authored A/B scene transitions inspired by [TransitionFX](https://github.com/EmbarrassingMoment/TransitionFX_Dev), including geometric wipes, animated grids, rings, stochastic masks, CRT collapse, pixelation and a custom grayscale texture mask. Select **hypershader Transition** in OBS, then the **Transitionfx** category and a **TFX:** preset. The [collection guide](../../docs/transitionfx.md) lists every effect and controls.

## Texture Channel Pack

Native four-input shader source with per-channel routing, inversion, constants and opaque channel previews. See the [Texture Workbench guide](../../tools/TEXTURE_WORKBENCH.md) for offline linear data packing and live source limitations.

## Artwork Atmosphere

A native source preset with a softly animated gradient and editable
fallback colors. In source properties, select **Beatmap artwork palette**
and choose the visible Rhythm Workshop key overlay that already uses
beatmap artwork. No additional fetch, model or pixel capture is needed.

Single-pass native shaders can declare any of the following float4
uniforms: `hs_artwork_accent`, `hs_artwork_surface`,
`hs_artwork_secondary`, `hs_artwork_theme_accent`,
`hs_artwork_highlight`, `hs_artwork_text`. RGB is normalized sRGB;
alpha is 1 when a current palette exists, 0 otherwise. The unavailable
value is zero RGBA; use the alpha to mix with a shader's own fallback.
Multi-pass graph shaders currently receive unavailable, to avoid stale
baked passes. The UUID selection survives source rename. Source
disable/hide/removal, stale observations and missing provider return
to the authored fallback without rewriting any saved controls.

Actual native isolated OBS qualification:
`scripts/verify-artwork-palette.sh <hypershader.so> <jkps-overlay.so> <jkps-data> <jkps-test-dir>`.
Requires the local Rhythm Workshop test fixture header; no live provider.

## Ripple Pinch

Two horizon-pinch sources and two signal-driven echo/compression filters ported from Ripple Pinch. See [Ripple Pinch](../../docs/ripple-pinch.md).

## Anime.js v4 Logo Reveal

Two generative motion/lattice sources and two signal-driven onion-shear and rack-focus video filters ported from Anime.js v4 Logo Reveal. See [Anime.js v4 Logo Reveal](../../docs/animejs-v4-reveal.md).

## Triptych Inertia Field

Two generative inertial/advection sources and two signal-driven thermal and ink-bloom video filters ported from the Three.js / WebGL Triptych study. See [Triptych Inertia Field](../../docs/triptych-inertia-field.md).

## Shape-Outside Editorial

Two generative knot/gear sources and two signal-driven editorial repulsion and coral relief video filters ported from the Three.js `TorusKnotGeometry` + CSS `shape-outside` study. See [Shape-Outside Editorial](../../docs/shape-outside-editorial.md).

## Coral Knot Editorial

Two generative knot/wheel sources and two signal-driven contour-repulsion and specular-relief video filters ported from the Three.js TorusKnot and shape-outside editorial study. See [Coral Knot Editorial](../../docs/coral-knot-editorial.md).

### VCR DNA Generative & Filter Shaders

The shader library includes four native `.effect` implementations under `data/shaders/root/`; `tools/shader_tools/generate_platform_variants.py` generates optional gitignored Windows and macOS variants under `data/shaders/platform/windows/` and `data/shaders/platform/macos/`:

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
