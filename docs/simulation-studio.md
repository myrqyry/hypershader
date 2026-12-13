# Simulation Studio

## Pressure Fluid

Select **Simulation Studio - Pressure Fluid** in the native HyperShader
filter library. The first simulation effect uses the existing ordered
render graph and ordinary OBS texture rendering, not a new dock,
standalone source, compute backend or Vulkan device. It can run over a
Color Source for abstract fluid visuals or live video for source-driven
forcing and pigment. It is a two-dimensional, approximate solver.

The original implementation is inspired by the Navier–Stokes example
in [VulkanCppExamples](https://github.com/myemural/VulkanCppExamples/tree/master/Examples/AdvancedShaderProgramming/AdvancedComputeShaders/FluidSimulationNavierStokes).
No upstream shader code or standalone Vulkan application is imported.

### Simulation

All eight stages operate at one-quarter input width and height with
RGBA16F targets. Velocity advection uses the previous projected velocity,
bounded semi-Lagrangian sampling, optional explicit velocity diffusion, retention, buoyancy and a moving
procedural vortex with optional source-edge/audio forcing. Velocity is
stored in grid-cell units per 60 Hz reference step. The step is capped
at two reference steps after a delay. Boundary face velocity is zero
at the right and bottom edges, and the divergence stencil assumes zero
flux outside the left and top edges.

Divergence uses backward differences; pressure uses four Jacobi
iterations with a previous-frame warm start, a Neumann boundary stencil
and bounded pressure. Projection subtracts the matching forward
pressure gradient. Pressure, projected velocity and dye persist across
frames. Temporary stages use explicit transient lifetimes; the scheduler
reuses compatible intermediate surfaces when their lifetimes end.

Dye is advected with the projected velocity, decays, and receives
pigment from the moving emitter and optional video influence.
Draw composites the dye at full source size, preserves input alpha,
and returns exact dry output at zero mix. Simulation state can continue
advancing while mix is zero. This is not an exact incompressible solver:
the finite iteration count, half-float quantization, time-step cap and
velocity/pressure clamps leave residual divergence. The solver uses
an approximate face-velocity layout and an optional bounded diffusion stencil
(viscosity times step at most .24). It does not solve obstacle boundaries,
three-dimensional smoke or volumetric lighting.

### Controls

| Control | Purpose |
| --- | --- |
| Vortex Force | Moving swirl and radial forcing |
| Buoyancy | Upward or downward density-driven acceleration |
| Video Edge Force | Source gradient influence |
| Velocity Retention | Velocity damping per reference step |
| Viscosity | Optional four-neighbor velocity diffusion (0–.12, default 0) |
| Pressure Projection | Blend from unprojected to projected velocity |
| Audio Force | Low-band audio influence |
| Pigment Injection | Emission strength |
| Pigment Retention | Dye persistence per reference step |
| Pigment Hue | Procedural palette |
| Video Pigment | Source color and brightness influence |
| Effect Mix | Composite strength; zero is exact dry |
| Diagnostic | 0 pigment, 1 divergence, 2 velocity |

Diagnostic 1 displays absolute pre-projection divergence in red and
absolute post-projection divergence in green using the same scale.
Diagnostic 2 displays signed velocity in red/green, with neutral
mid-gray components. Use full effect mix to inspect diagnostics without
the underlying video. Diagnostic values are display-quantized, not
floating-point readback.

### Qualification

    bash scripts/verify-shipped-shaders.sh MODULE DATA filter.simulation_fluid.effect

The shipped-effect audit runs this case through the actual native
HyperShader filter and verifies the 8-pass render graph, evolving
output, diagnostic reduction, pressure-off parity, all thirteen control
properties, exact zero-mix bypass and alpha preservation on a translucent
fixture. The isolated 160x96 output (40x24 simulation grid) passed on
Mesa llvmpipe and NVIDIA RTX 2070 SUPER OpenGL.

| Renderer | Pre divergence diagnostic sum | Post sum | Post/pre |
| --- | ---: | ---: | ---: |
| Mesa llvmpipe | 67840 | 3728 | 5.50% |
| NVIDIA RTX 2070 SUPER | 66224 | 3328 | 5.03% |

At maximum viscosity, immediately following the projection-disabled test,
the diagnostic also passed on both renderers (post/pre 74.4% on Mesa and
75.5% on NVIDIA); this is not an isolated viscosity-quality benchmark.

These are summed 8-bit diagnostic channel values from individual
synthetic frames, not a floating-point divergence norm, general
convergence bound, or full-resolution speed measurement. Live audio
input response, 1080p/4K throughput, actual stream contention,
cross-platform rendering and numerical stability over prolonged sessions
remain unqualified.

### Continuation

The verified filter is a first native simulation milestone. It does
not implement the proposed standalone Simulation Studio dock or shared
Vulkan compute backend. Three-dimensional volumetric smoke, FFT ocean,
cloth/N-body simulation, obstacle-aware fluid domains and adaptive
simulation resolution remain separate work. A shared backend requires
explicit OBS texture interoperability and synchronization qualification.
