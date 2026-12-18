# Infinite Gallery

Four native single-pass OBS effects ported from the Infinite Gallery
(`IG-2026 / ROLL_MEDIA_GALLERY`) GLSL ES 3.00 study: two architectural
corridor/interference sources and two signal-driven live video filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Frenet Corridor Raymarcher | `source.ig_frenet_corridor.effect` | Spline-warped rectangular tunnel SDF with banking roll, `fwidth` grid and floor reflection |
| Source | Counter-Rotating Moire Field | `source.ig_moire_field.effect` | Dual-angle interference gratings with flux warp, depth pulse and 24fps quantization |
| Filter | Horizon Floor Reflection & Edge Halo | `filter.ig_horizon_reflect.effect` | 9-tap Sobel edge-energy cyan-ice halo and inverted obsidian floor reflection |
| Filter | 24fps Kinetic Flux Refractor | `filter.ig_flux_refractor.effect` | Contour-tangent advection with luminance-gated moire fringes and scanline sweep |
