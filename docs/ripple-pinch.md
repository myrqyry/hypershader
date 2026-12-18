# Ripple Pinch

Four native single-pass OBS effects ported from the Ripple Pinch
(`input_file_0.js` / `RippleRenderer`) GLSL ES 3.00 study: two horizon-pinch
and SDF-singularity sources and two signal-driven echo/compression filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Horizon Pinch Strata | `source.rp_horizon_strata.effect` | Analytic dual-hemisphere perspective bands with `pow(depth, 1.7)` inversion, coherent linear shear and gold cap |
| Source | Anisotropic Slit Singularity | `source.rp_slit_singularity.effect` | Back-to-front 2.5D SDF monolith stack morphing between point-pinch and horizontal slit collapse |
| Filter | Convergent Echo Slit-Stack | `filter.rp_echo_stack.effect` | Luminance-keyed receding video echoes with cyclic sunset print inks and linear shear |
| Filter | Bilateral Horizon Compression | `filter.rp_horizon_compression.effect` | Edge-reactive bilateral perspective compression toward the central slit with spectral ink dispersion |
