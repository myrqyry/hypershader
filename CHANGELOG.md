# Changelog

Changes listed here describe the current development branch, not a
published binary release or a promise of platform parity.

## Unreleased — native resource reuse and Sight relighting qualification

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
