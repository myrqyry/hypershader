# Material Studies

Six independently authored native single-pass OBS effects inspired by physical
material and surface studies (dispersive capillary ripples, crazed celadon
ceramic glaze with kintsugi gold seams, banded agate geodes with faceted druzy
quartz, chipped enamel over brushed brass with V-cut engraving, coalesced
capillary meniscus droplets on glass, and interlaced woven micro-fibre
textiles). No external textures, 3D meshes or third-party shader dependencies
are required.

Select the effects by their display names in the hypershader source or filter
picker.

| Lane | Effect | File | Method | Standard work per pixel |
| --- | --- | --- | --- | --- |
| Source | Capillary Wave Pool | `source.matstudy_capillary_pool.effect` | 4 moving dispersive ripple packets + breeze ripples, refracted Voronoi pebble bed, curvature-focused caustics and Beer-Lambert teal absorption | Analytical (0 taps) |
| Source | Crazed Celadon & Kintsugi | `source.matstudy_celadon_kintsugi.effect` | Exact two-pass Voronoi shard/craze distance, pooled celadon glaze subsurface tint and brushed metallic gold kintsugi lacquer seams | Analytical (0 taps) |
| Source | Banded Agate Geode | `source.matstudy_agate_geode.effect` | Domain-warped botryoidal chalcedony strata with parallax inner-band layer and high-frequency Voronoi faceted druzy quartz cavity | Analytical (0 taps) |
| Filter | Chipped Enamel & V-Engraving | `filter.matstudy_chipped_enamel.effect` | Luminance-gradient and FBM coating chipping with beveled primer rim and drop shadow over brushed metal, plus darkness-modulated V-cut grooves | 5 input samples |
| Filter | Capillary Meniscus Refraction | `filter.matstudy_meniscus_refract.effect` | Two-scale smooth-min coalesced creeping droplets refracting live footage with dispersion, TIR meniscus rim, catchlights and glass condensation | 8 input samples |
| Filter | Woven Textile Micro-Fibre | `filter.matstudy_woven_textile.effect` | Interlaced warp/weft cylindrical yarn threads tinted by cell-sampled footage with twisted fibre striations, crossing occlusion and grazing sheen | 2 input samples |

Filters sample associated input via `hs_feedback_straight`, produce straight
Draw output, preserve center alpha, and short-circuit to straight source color
at Mix zero. Sources apply ACES filmic tone mapping and gamma encoding. Time
wraps modulo 600 seconds to avoid long-session floating-point drift.

## Curated setting recipes

Each row lists controls in the order shown. Defaults are the Signature recipe.
Subtle and Extreme are manual recipes (not separate dropdown entries).

| Effect | Controls in order | Subtle | Signature | Extreme |
| --- | --- | --- | --- | --- |
| Capillary Pool | Wave Speed, Capillary Frequency, Caustic Gain, Pool Depth, Water Tint, Exposure | .4, 7, .65, .36, .2, 1.0 | .75, 10, 1.15, .52, .35, 1.05 | 1.6, 15, 1.9, .95, .75, 1.2 |
| Celadon Kintsugi | Shard Scale, Kintsugi Width, Gold Roughness, Glaze Pooling, Studio Light Orbit, Exposure | 3.8, .022, .32, .6, .2, 1.0 | 5.2, .032, .24, .85, .42, 1.05 | 9.0, .055, .14, 1.35, .95, 1.15 |
| Agate Geode | Strata Frequency, Botryoidal Warp, Druzy Cavity Size, Druzy Sparkle, Light Orbit Speed, Exposure | 12, .14, .18, .75, .22, 1.0 | 19, .24, .24, 1.35, .45, 1.05 | 34, .44, .34, 2.2, .95, 1.15 |
| Chipped Enamel | Mix, Enamel Chipping, Enamel Gloss, V-Engrave Lines, Groove Depth, Brass Substrate | .65, .28, .55, 88, .35, .45 | 1.0, .52, .85, 68, .62, .65 | 1.0, .82, 1.25, 42, .92, .95 |
| Meniscus Refract | Mix, Droplet Scale, Refraction, Gravity Creep, Glass Condensation, Meniscus Specular | .65, 10.5, .024, .16, .18, .55 | 1.0, 7.5, .045, .32, .38, .95 | 1.0, 4.5, .095, .85, .75, 1.65 |
| Woven Textile | Mix, Weave Density, Yarn Thickness, Fibre Twist, Grazing Sheen, Crossing Occlusion | .65, 64, .84, .4, .32, .4 | 1.0, 44, .78, .65, .55, .62 | 1.0, 24, .68, .95, 1.15, .88 |

## Native qualification

Run the focused native suite against a built module and data directory:

```sh
bash scripts/verify-shipped-shaders.sh build-rs/hypershader.so data --matstudy
```

For an available physical GPU X display, set `HS_TEST_HARDWARE_GL=1` and check
the adapter line.

The focused suite checks all six entries for native compilation, visible
control registration, actual pixel readback, visible animation on the three
generators, correct source/filter classification, no unrequested
audio/Sight/texture inputs, exact filter bypass at Mix zero, and translucent
alpha preservation. This is not a 4K frame-rate benchmark, cross-platform
qualification, or a live broadcast test.
