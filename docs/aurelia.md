# Aurelia atmosphere collection

Original HyperShader procedural sources inspired by a supplied atmospheric
shaderpack design brief, not a Solas port or Minecraft shaderpack.

Choose a HyperShader Source and the Aurelia collection. All five effects
have runtime-editable parameters grouped by purpose. They do not read or
warp any upstream video pixels. They are standalone backgrounds, not
geometry-aware overlays or beauty filters.

| Source | Editable controls beyond common exposure, opacity, speed and seed |
| --- | --- |
| Aurora Veil | Activity, frequency, height, width, wave amplitude, star density/intensity, sky and aurora colors |
| Stellar Nursery | Scale, dust density, turbulence, emission, star density/size/intensity, three colors |
| Event Horizon | Radius, ring width, disk inclination/rotation, generated-star lensing, disk extent/emission, stars and three colors |
| Cloud Sea | Coverage, optical density, scale, layer thickness/altitude, wind direction, sun position/strength, four colors |
| Karman Sky | Normalized altitude, horizon, haze, sun position/radius/emission, rainbow intensity/radius/width, stars and four colors |

Shared original helpers in `data/stdlib/aurelia.glsl` implement procedural
noise, star fields, aspect correction and a single SDR display mapping
following linear-light accumulation. Palette values are treated as
linear working values; this is not an HDR output or verified color-managed
Minecraft pipeline. Event Horizon bends only its generated stars; it
does not simulate general relativity or sample a real background. Cloud
Sea is a bounded 16-step layered approximation, not a world-space
volumetric cloud system. Karman Sky is an artistic altitude transition
rather than physical atmospheric scattering.

The source brief also proposes game-world lighting, PBR/LPV, Minecraft
mod integration and optical postprocessing. Those are outside this
collection's scope. No original Solas source was provided or copied.

Tests: `python3 scripts/verify-aurelia-assets.py`, and
`bash scripts/verify-aurelia-gpu.sh`. The latter checks default rendering,
time response, fully transparent zero opacity, and pixel response to each
of the 79 artist controls. The native source audit independently verifies all 79 OBS property controls are visible and correctly typed. Set HS_AURELIA_CURRENT_DISPLAY=1 to qualify an
existing physical GPU display in an isolated libobs process. Full artistic
review, high-resolution performance and non-Linux qualification remain
outstanding.
