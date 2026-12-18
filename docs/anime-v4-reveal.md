# Anime.js v4 Logo Reveal

Four native single-pass OBS effects ported from the Anime.js v4 Logo Reveal
motion study (`FALL` / `WIGGLE`, `SWEECH`, and `FOUR`): two generative
sources and two signal-driven live video filters.

| Lane | Effect | File | Method |
| --- | --- | --- | --- |
| Source | Elastic Whip & Ground Caustics | `source.av4_elastic_whip.effect` | Quadratic Bezier filament SDF with damped harmonic overshoot, impact rings and floor reflection |
| Source | Sweech Onion-Skin Shear Lattice | `source.av4_sweech_lattice.effect` | Center-staggered sheared monolith grid with elastic rebound and 5-step onion-skin ghosts |
| Filter | Sweech Anisotropic Onion-Shear | `filter.av4_sweech_shear.effect` | Sobel edge-energy detector with elastic italic shear and 6-tap vermilion/cyan trails |
| Filter | Rack-Focus FOUR Optical Defocus | `filter.av4_rack_focus.effect` | 16-tap Vogel-disk rack-focus bokeh with vermilion highlight bloom and charcoal shadow lift |
