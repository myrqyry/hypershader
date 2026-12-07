# Certified static artist-compositor reuse on main

Reconciles the feature from 483a8fe (feature/source-render-graphs)
without merging its 98-commit divergent development history into
current main e6063af. Current native graph, Voronoi, Pipeline Studio,
optional dock and Sight presence paths are preserved.

Global Overrides > Reuse certified static composition retains the
original explicit opt-in and default-off behavior. Only existing
artist-composited filters with direct, cooperating opaque SDR input
qualify. The final compositor still executes every draw. No additional
GPU surface, model, thread or plugin link dependency.

The existing graph_bind_controls path records the actual bound
float/int/bool words (up to 32), not a second settings read.
Reflection rejects unknown/dynamic uniforms, named textures, audio,
mapping routes, native MediaPipe, feedback, graphs and HDR.
The existing Sight/Renderloom content path helper reads the producer
generation/revision before and after capture and retains strong
references for that scope. Cache key includes weak source identity,
geometry, effect, graphics context, cull, linear/sRGB state and actual
scalar words. Invalidated on effect swap, target release and ineligible
render route. Static opt-in offscreen draw normalizes blending, while
the final compositor retains caller state. Custom-draw sources and
upstream filters render directly, not inside another effect loop.
The producer must honor the tick-latched revision contract.
No assertion of general arbitrary graphics-state equivalence,
context loss, multi-platform or live performance qualification.

## Actual verification

Original recovered regression fails against installed e6063af:
20/20 upstream draws, 0 cache hits, missing property and stats.
Headless candidate and full Qt/native-graph candidate each pass
ordinary/custom static cases (20 -> 0 upstream and shader draws,
20 hits, exact RGBA, changed source/control and unknown-provider
fallback); animated and two-buffer graphs have 20 changing draws,
zero hits. Existing baked-graph test passed (2 baked draws, 8 hits,
8 live draws, 2 reload bakes). Three real optional-dock lifecycle
phases, 20 checks, and Pipeline Studio, 20 checks, passed.
Actual Sight generator CUDA model integration against both candidates:
three distinct exports, exact final pixels; generator 20/0 draws,
shader 20/0, hits=20, equal=1; animated fallback and recovery pass.
The original failing test was not weakened or skipped.
Software OpenGL isolated host; generator uses actual CUDA inference.
No whole HyperShader regression suite or physical camera test.

Receipts: Windows AI-Storage wake-probe.Gay4nj/hypershader-exact-main.
Original branch remains intact; graph-specific exact reuse and other
branch-only features are not merged by this scoped reconciliation.

## Installed acceptance

Full Qt/native-graph candidate installed in both existing per-user
module layouts with matching SHA-256 and verified rollback copies.
The first registered Sight test passed the cache/recovery assertions
but failed its earlier invalid-schedule status assertion; rolled back.
Expected invalid-schedule warning was logged, so the specific
transient status failure is still open (not proven fixed). Reinstalled
the same candidate, unchanged test passed three consecutive complete
runs, including invalid schedule rejection, cache pixel parity and
fallback/recovery. Retain first failure and all three passing JUnit
reports. No source settings, user scenes or dock state changed.
No push or broad branch merge.

## Follow-up failure correction

Sight 62e62b0 reproduced the unrelated invalid-schedule status loss:
a deferred duplicate OBS update erased the worker failure and recovery
revision. Effective generation settings are now compared before
invalidating the failed job. Six focused Sight tests passed, including
actual CUDA generation and HyperShader exact composition. The current
full Qt mainline also includes the separate Soma particle composer
0feb467; rebuilt exact composition cases and the authenticated local
Soma particle host probe passed. See the Sight verification document
2026-12-06-generator-failure-status.md for the RED/GREEN evidence.
