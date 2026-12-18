# Triptych Inertia Field

Four native single-pass OBS effects ported from the Three.js / WebGL Triptych
GLSL study: two generative inertial/advection sources and two signal-driven
thermal and ink-bloom video filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Inertial Magma Cauldrons | `source.triptych_magma_cauldrons.effect` | 10-node inertial wake with fBm crust fracturing, thermal magma ramp, ACES roll-off and luma-weighted grain |
| Source | Nested Indigo Advection | `source.triptych_indigo_advection.effect` | Two-stage `q -> r` fBm fluid warp with sumi-indigo void blending and violet-cyan rim caustics |
| Filter | Thermal Wake & Crust Relief | `filter.triptych_thermal_wake.effect` | Sobel edge ignition with fBm crust fracturing, magma ramp, slate retention and film grain |
| Filter | Ink-Bloom Structure Advection | `filter.triptych_ink_bloom.effect` | Two-stage `q -> r` fBm shadow advection with sumi-indigo tinting and highlight anchoring |
