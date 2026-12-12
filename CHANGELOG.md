# Changelog

Changes listed here describe the current development branch, not a
published binary release or a promise of platform parity.

## Unreleased — transient render targets and first-use reliability

- Explicit transient lifetime descriptors and compatible physical target
  reuse for named filter graphs; no automatic lifetime inference.
- Convert Detail Pixel Art, Particle Fountain sprite rendering and Voronoi
  Assembly live passes, preserving actual history and baked geometry.
  Calculated combined 1080p SDR payload savings: about 10.55 MiB.
- Complete-document JSON parsing, validated vocabulary loading and cleanup,
  null-safe timer reset, audio mix-probe thread joining and consistent FFT
  normalization with or without smoothing storage.
- Improve dock onboarding, compatible target guidance, compiler error
  recovery, visible AI repair, writable Save As exports, compiler Retry,
  and conditional audio diagnostics.
- Preserve slider, keyboard and combo interaction; restore focus after
  same-instance commits. Deliver compile completion notifications to
  inactive sources on the UI thread.
- Native Linux checks: cold-start dock 18/18, live catalog 15/15, Play and
  Library hover regression 7/7; Mesa/NVIDIA graph and effect checks.
  Transient allocator and Pixel Art live resizing passed. Particle and
  Voronoi effect-specific live resizing, measured VRAM/timing, optional
  LiteRT inference and cross-platform interactive previews remain open.

## Unreleased — organic materials, native geometry and shader authoring

### Added

- Living Field: five persistent reaction-diffusion material looks, optional
  source and audio excitation, and independent Sight matte/depth/linked-flow
  injection, transport and clipping.
- Pattern Studio: Living: three independent material slots using persistent
  reaction-diffusion fields, while retaining the existing keying controls.
- Organic Dissolve: a persistent native transition graph.
- Named filter graphs now support paired fixed width/height descriptors
  (1–8192, divisor 1) and RGBA32F format 2, including baked textures and
  exact two-history allocation accounting.
- Voronoi Assembly: original finite radial tessellation of 48 convex prisms,
  cached geometry, compact live poses, conservative primary and backdrop
  shadow bins, manual/time/beat controls, four material looks and optional
  four-sample antialiasing.
- Optional Soma generation in the native shader builder: explicit model
  sharing, recoverable draft delivery and cancellation without automatic Apply.

- Voronoi Assembly: optional perspective orbit camera, conservative
  perspective primary/backdrop shadow bins, inter-shard shadows, direct
  GGX roughness/metalness and four-ray local ambient occlusion.
  Existing orthographic/classic defaults remain. Native Mesa and
  NVIDIA RTX 2070 SUPER probes passed; no frame-rate claim.

- Voronoi Assembly: optional five-tap soft shadows with conservative
  projected bounds, a compact 48x2 direct/AO receiver mask pass, and
  deterministic landing with damped hops and a backdrop support bound.
  Zero softness and classic motion retain existing behavior. Offline
  NVIDIA timing at 720p/1080p measured 2.57–4.20x acceleration
  across six byte-identical comparisons; not a streaming FPS claim.

- VFX Lab: Voronoi Assembly, a stateless 48-cell radial A/B panel
  turnover with independent scatter, stagger, depth selection, edge
  shading and exact scene endpoints. Both filter and transition
  regenerate from the same original convex geometry generator.

- Voronoi Assembly: optional studio or texture-input panorama lighting,
  five prefiltered directional bands, independent diffuse/specular
  strength, environment rotation and GGX roughness/metalness response.
  Missing input and disabled lighting retain exact previous output.

- Voronoi Assembly: periodic Streaming mosaic topology with 48
  additional baked cells, bidirectional manual/automatic travel,
  periodic primary/shadow/AO queries and unchanged 48-row live pose
  storage. Radial assembly stays the default. Streaming is orthographic
  and periodic rather than an unbounded sequence of unique cells.

- Declarative pipeline authoring: versioned JSON schedule, explicit
  current/previous reads, fixed/relative sizing, formats, baked-pass
  validation, deterministic native effect generation and a persistent
  glow example. Headless CLI only; existing graph editor unchanged.

- Pipeline diagnostics: generated source-map bundles, isolated real libobs
  compile checks, SHA-256 receipts, stage/JSON-pointer attribution,
  backend-vs-effect coordinate distinction and contract error locations.

- Local pipeline modules: reusable typed expression helpers, transitive
  import validation and deduplication, module source maps and deterministic
  dependency SHA-256 build keys. Modular glow rendered on Mesa/NVIDIA.
  No native compilation cache or new runtime.

- Conservative native effect-to-pipeline conversion: named-pass subset,
  canonical sampler mapping, explicit previous-frame aliases, slider
  labels/groups, rejection of unsupported constructs. Four original vs
  regenerated fixtures matched byte-for-byte across 13 frames each on
  Mesa and NVIDIA; arbitrary helper-heavy effects remain unsupported.

- Typed module AST inspection, reflected pass graph and allocation budget,
  bounded CPU expression evaluation with nonfinite traces, explicit
  resolution-only quality variants and a reusable GGX material lab.
  CPU/native material comparison qualified on Mesa and NVIDIA.

- Native Pipeline tab: editable source, local module resolution, pass
  dependency diagram and table, memory/risk inspection, CPU trace,
  resolution variants, supported native conversion and private Builder
  validation; isolated OBS frontend regression.

- Forward-mode automatic differentiation for typed float module helpers,
  scalar/vector Jacobians, conservative source-located domain failures,
  native Pipeline Differentiate action and gradient-lab CPU/native
  finite-difference comparison on Mesa/NVIDIA.

- Native analytic derivative generation from typed module functions,
  selected Jacobian rows, exact-expression reuse and dead temporary
  removal, source-mapped generated helpers, and CPU/native comparisons
  for scalar and vector outputs. Runtime domains remain caller-owned.

- Opt-in exact binary32 constant folding in typed module helpers;
  content-addressed generated-artifact cache with compiler/dependency
  invalidation, corruption recovery, bounded storage, native dock
  cache controls and native optimized/unoptimized pixel parity.

- Editable typed helper expression graphs in Pipeline Studio: validated
  token edits and compatible subtree copies, revision-checked draft
  overrides, unchanged shared module files, override source mapping,
  derivative regeneration and native CPU/GPU output checks.

- Reusable metallic/roughness GGX/Smith material library with Schlick
  Fresnel, approximate dielectric clearcoat, material swatch and
  interactive source-alpha-preserving PBR sphere pipeline examples.
  Independent BRDF reference and focused Mesa/NVIDIA native tests.

### Verification and limits

- Fixed-size full-float native graph tests: 11 runtime modes, 11 malformed
  descriptors rejected, baked reuse/reload/resize and exact numeric data
  above half-float range; existing transition graph regression passed.
- Voronoi Assembly: real Linux libobs SDR rendering, exact binned/unbinned
  output in tested phases/light angles/AA modes, manual determinism,
  responsive controls, zero-mix and alpha parity. Full root catalog 56/56;
  208 pinned data assets staged. No physical-GPU timing claim, infinite
  topology, real PCM qualification, or HDR/non-Linux runtime claim.
- The private Vor∞noi reference adaptation is not distributed with the
  project. The shipped effect uses independently authored finite geometry.
- Soma's isolated host probe verifies the integration contract with a
  deterministic loopback fixture, not actual model output quality.

See [Voronoi Assembly](docs/voronoi-assembly.md), [Persistent render graphs](docs/TWO-BUFFER-GRAPH.md),
[Living Field](docs/living-field.md), [Pattern Studio](docs/pattern-studio.md),
[Transition graphs](docs/TRANSITION-GRAPHS.md) and [development checks](DEVELOPMENT.md).

## Native resource reuse and Sight relighting qualification

### Native resource reuse

- Preserve exact native face-surface geometry and empty maps; skip
  redundant vertex flushes and raster passes on unchanged coordinates.
- Reuse identical entity texture snapshots, retry failed transfers,
  and preserve shader reload and count binding behavior.
- Check the native inference slot before scaling, staging or mapping
  input. The final ONNX face regression skipped 194 of 491 capture
  requests while busy; all 297 staged frames were submitted.
- Repair the ONNX-only build without requiring LiteRT. Expose
  `hypershader_mp_capture_stats_v1` to optional diagnostics consumers;
  Aftermarket's native multi-module probe read real counters.
- These work-reduction checks are distinct from the reflection GPU
  measurements below; they do not establish a whole-frame speedup.
  LiteRT and cross-platform parity remain unqualified.

## Sight relighting and reflection qualification

### Added

- Sight Depth Relighting: optional contact shadows, ambient occlusion,
  local colour bounce and bounded relative-depth screen-space reflections.
- Separate Sight Temporal Reflections graph with receiver/donor motion
  checks, confidence and colour rejection, clear history and previews.
- Linked-flow predecessor gate and exact bound-resource timing/content
  diagnostics; known certified contradictions veto history. Older or
  uncertified sources retain conservative fallback behavior.
- Trace Quality in both effects: Full (default), Balanced, Economy and
  Resolution adaptive, with 24/16/8 or resolution-selected march caps.

### Improved

- Normalized depth-ceiling termination preserves the original lattice
  and output while skipping impossible intersections.
- Coarse budgets reuse Full spacing if the entire reachable Full
  lattice fits the cap; other rays keep their former stride.
- No additional runtime hierarchy, texture, buffering, model or
  blocking GPU timer retrieval is needed for these trace improvements.

### Verified and limitations

- Native translation, reflection, history, graph provenance and
  release-asset tests passed in focused runs; the full suite is not
  claimed. NVIDIA RTX 2070 SUPER: 48 termination and 48 refinement
  comparisons passed, with 199,475 aggregate recovered Full-reference
  hit pixels and no previously retained Full hits lost.
- Actual CUDA Depth Anything V2 and NVIDIA GL integration passed;
  the existing contact-shadow assertion failed once and passed on retry.
- Offline GPU timestamps measured approximately 1.8–2.5% lower median
  Full hit-pass interval for termination in the tested configurations.
  Refinement added 0.0014–0.0072 ms median adaptive hit-pass time.
  Neither establishes whole-filter latency or statistically robust
  hardware-general throughput gains.
- Hierarchical depth-tile skipping and cache were evaluated but not
  promoted: byte-identical fixtures, slower measured software execution.
- No metric/world-space reflections, off-screen geometry recovery,
  guaranteed synchronized frames, demonstrated live flicker reduction,
  HDR reflection qualification or Windows/macOS runtime claim.

See [the current effect guide](docs/sight-relighting.md), including
historical research, exact commands and verification boundaries, and
[development checks](DEVELOPMENT.md).
