# Anime.js v4 Logo Reveal

Four native single-pass OBS effects ported from the Anime.js v4 Logo Reveal
GLSL ES 3.00 study: two generative motion/lattice sources and two
signal-driven onion-shear and rack-focus video filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Elastic Whip & Ground Caustics | `source.av4_elastic_whip.effect` | Analytic quadratic Bezier SDF with damped harmonic overshoot, floor reflection and impact rings |
| Source | Sweech Onion-Skin Lattice | `source.av4_sweech_lattice.effect` | Center-staggered sheared monolith grid with 5-phase vermilion/cyan onion-skin trails |
| Filter | Sweech Anisotropic Onion-Shear | `filter.av4_onion_shear.effect` | Sobel edge-energy detector with elastic italic shear and 6-tap directional onion-skin echoes |
| Filter | Rack-Focus FOUR Defocus | `filter.av4_rack_focus.effect` | 16-tap Vogel-disk rack-focus bokeh with vermilion highlight bloom and charcoal shadow grounding |
