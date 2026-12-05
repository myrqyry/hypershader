# Persistent A/B transition graphs

The named-pass scheduler now has an explicitly opted-in transition lane.
The existing filter schedule, standalone source behavior and ordinary
single-pass transitions are unchanged.

## Shader contract

In addition to the named pass declarations documented in
[TWO-BUFFER-GRAPH.md](TWO-BUFFER-GRAPH.md), declare:

```hlsl
uniform int hs_graph_transition = 1;
uniform float hs_transition_progress;
// Optional read-only progress snapshot:
uniform float hs_transition_previous_progress;
uniform float hs_transition_delta_progress;
uniform texture2d hs_input0;
uniform texture2d hs_input1;
```

A named graph without the opt-in still belongs to the filter lane.
An opted-in graph must have contiguous validated named passes and typed
progress uniforms. Standalone sources and filters reject this opt-in.
The transition callback borrows the outgoing and incoming scene textures
from libobs, without CPU readback or an additional scene capture. Both
textures (and their actual dimensions) and the three progress values are
rebound in every pass and Draw. The optional image uniform aliases A.
The same bounded scheduler and allocation admission check own the
ping-pong targets; the budget conservatively reserves full-sized
surfaces even though A and B are borrowed.

For the first successful interior frame, previous equals current and
delta is zero. On subsequent successful interior renders, delta is the
nonnegative difference from the previous successful progress. Multiple
renders at the same progress have zero delta: shaders must gate any
progress-dependent state update on that value rather than on render
count or wall time. A backward seek or forward jump greater than 0.125
discards history rather than replaying missing steps. New shader,
dimensions, transition lifecycle notification and resource failure also
invalidate the graph. The start/stop callbacks publish only atomic
epochs; graphics resources are retired in the render path, not from a
libobs lifecycle callback holding its own locks. A stopped transition
that is not rendered again may retain its bounded allocation until the
next render or instance destruction.

The host draws the corresponding input at progress endpoints, bypassing
the graph and global compositor there. Unsupported formats (including
HDR), missing inputs, budget rejection and graph failure choose a
direct A/B cut without using stale state. The initial supported path is
SDR GS_RGBA. Arbitrary reverse replay, reconstruction of missed births,
HDR color handling, and dual-scene Sight inputs are not implemented.
The Builder's generic private filter validation is still filter-oriented;
use the installed Transition preset or a custom file on a hypershader
transition to load these graphs.

## Ember Disintegration

Select **VFX: Ember Disintegration** in **Scene Transitions → hypershader
Transition → Vfx Lab**. Independently derived from the edge-dissolve and
emitted-secondary-matter behavior documented in the Fab reference study.
[Reference: Dissolve & Disintegration FX](https://www.fab.com/listings/56324559-2489-4a71-b2cc-10d6f57da165).
The original Ember Erosion remains a cheaper stateless choice.

Both share the same field and progress-to-threshold function in
`data/stdlib/transition_emission.glsl`. The state pass assigns up to 64
stratified deterministic sample origins. At a forward threshold
crossing it captures the outgoing scene's color, origin and interpolated
birth progress into two RGBA16F texels. The reduced-resolution sprite
pass reads that private state and computes scatter, gravity, size and
fade from elapsed normalized transition progress. The final pass
composites debris over the shared erosion mask. Debris mix zero is
pixel-identical to the stateless effect at matched settings. The
source-color sample is retained, even when the live scene changes.

Controls include count, seed, lifetime, radius, scatter, gravity and
mix, plus the common erosion controls. The lifetime and motion are in
normalized progress units, so they scale with the OBS transition duration.
The earliest threshold crossings before the first sampled interior
frame and those skipped by large seeks are not reconstructed. Set
field/seed controls before the transition; changing them mid-flight
changes the deterministic field. This is a fixed 64-slot, per-pixel
sprite renderer, not the future batched 1k+ particle path.

## Organic Dissolve

Select **VFX: Organic Dissolve** in Vfx Lab. One half-resolution RGBA16F
named pass retains the two Gray–Scott concentrations, reveal coverage
and a chemistry identifier. Three feed/kill choices follow the
[TuringPatterns](https://github.com/pmontalb/TuringPatterns) preset
parameters, independently implemented with a four-neighbor stencil.
The advancing threshold combines the evolving field with seeded noise.
Coverage takes the maximum of the last successful coverage and current
candidate: an ordinary forward render cannot uncover outgoing pixels
already revealed. The optional tinted frontier glow follows partial
coverage; zero glow gives a pure A/B mix.

The solver runs one bounded explicit step on forward progress only
(step size at most 1); repeated progress retains the state exactly.
Backward seeks, large forward jumps and lifecycle resets reconstruct
the deterministic seed at the requested progress, not the missed
history. A chemistry change also resets the field. Set seed spacing,
chemistry, strength, timing bias and softness before starting; their
simulation changes take effect on a forward step or reset, while glow
is a display control. Growth zero freezes chemistry but not reveal.
The trajectory is dependent on progress sampling frequency; there is
no fixed-step replay or scientific accuracy claim. At 1080p the two
half-resolution RGBA16F textures require about 7.9 MiB before host reserve.

The native opaque SDR regression checks all three chemistries, growth
versus frozen chemistry, forward coverage monotonicity, exact hold,
deterministic seek/reset, exact near-endpoint and endpoint images, and
native control registration. Hardware performance, HDR, transparent
inputs and non-Linux paths are not yet qualified.

## Verification

```sh
scripts/verify-transition-graph.sh /path/to/hypershader.so /path/to/data
scripts/verify-transition-particles.sh /path/to/hypershader.so /path/to/data
scripts/verify-organic-transition.sh /path/to/hypershader.so /path/to/data
scripts/verify-vfx-lab.sh /path/to/hypershader.so /path/to/data
```

Actual libobs fixtures verify A/B/progress bindings in both ordered
passes and Draw, exact endpoints, repeated-progress parity, accumulation,
forward/backward seek reset, interrupted restart, reverse scene ownership
and large-scene budget rejection with recovery. The disintegration probe
changes outgoing red to green while holding progress: retained red
pixels prove birth-time sampling. It checks exact hold, zero-debris
parity with the original erosion, rewound-state clearing and exact B.
Linux software OpenGL; no physical-GPU performance, cross-platform,
in-progress resize, positive Sight or HDR qualification.
