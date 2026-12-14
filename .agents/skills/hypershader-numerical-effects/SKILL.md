---
name: hypershader-numerical-effects
description: Use when implementing, debugging, importing or optimizing HyperShader numerical effects, iterative GPU solvers, fixed-grid simulations, generated native effects, packed data textures or CPU/GPU numerical parity. Not for ordinary shader color adjustments, native dock styling, audio DSP, model training or build-only tasks.
---

# HyperShader numerical effects

Read AGENTS.md, DEVELOPMENT.md and the relevant parts of
docs/TWO-BUFFER-GRAPH.md. For curve reconstruction and packed constraints,
consult docs/diffusion-curves.md.

## Procedure

1. Define the numerical contract before choosing the GPU implementation:
   input geometry, units, boundary conditions, fixed constraints, precision,
   permitted error, resource limits and failure behavior. Keep solver grid,
   source geometry and display geometry independent.

2. Establish an independent reference. Test known solutions and invariants
   before optimizing. For iterative reconstruction, recompute the actual
   residual independently of the solver's internal convergence estimate.
   Reject unconverged output when the operation promises a tolerance.

3. Use the existing native pass scheduler. Declare actual texture precision,
   fixed dimensions, persistent history and inclusive transient lifetimes.
   Bake only immutable dependencies. Keep mutable or dense numeric data in
   validated textures when embedding it in shader source becomes excessive.
   Never silently reduce requested precision or solver resolution.

4. Qualify the generated effect through the real native module.
   Compilation is necessary but does not prove correct rendering.
   Compare actual pixels with the independent reference and check:
   - exact fixed constraints and masks, within the stated encoding precision;
   - odd dimensions and partial reduction tiles;
   - maximum supported geometry and dense varying data;
   - reset, disabled effect, missing inputs and replacement recovery;
   - persistent state across multiple renders;
   - actual source activation and multiple phases for animated effects.

5. Optimize the measured bottleneck. Prefer parallel bounded reductions
   over long serial per-fragment scans where the runtime permits.
   Preserve the numerical acceptance criteria. Compare old and new
   implementations on the same module, fixture and graphics backend.
   Report convergence frame count separately from cost per draw.

## Failure and delivery boundaries

Do not label arithmetic convergence stopping as skipped GPU dispatches.
Do not infer driver limits from a conservative authoring budget.

Use the existing authoring and native verification scripts in DEVELOPMENT.md.
Exercise Mesa and a physical GPU when available; report only tested backends.
If a required runtime is unavailable, preserve the verified layers and the
exact unqualified boundary.

For installation or packaging, use the repository's established staged
candidate workflow. A passing isolated render does not authorize publishing.

Completion: the actual native effect produces the intended output,
preserves its numerical and lifecycle contracts, and has measured evidence
for any performance claim.

See [SOURCES.md](SOURCES.md) and [EVALS.md](EVALS.md) for lineage and
designed behavioral evaluations.
