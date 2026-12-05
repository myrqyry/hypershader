# Living Field

Select **Living Field** in a hypershader filter. It is a first-party
screen-space artistic material, not a scientific solver or an AI model.

- **Coral growth**, **Cell division**, and **Labyrinth** use Gray–Scott
  chemistry with distinct feed/kill parameters.
- **Spiral waves** use Barkley excitation and recovery.
- **Nerve pulses** use signed FitzHugh–Nagumo excitation and recovery.
- Set Simulation rate to zero to freeze the field. Changing the pattern
  reinitializes it; seed spacing controls the Gray–Scott initialization
  and audio deposition. Use the native history reset to reseed.
- Source luminance injection is optional (off by default); Audio excitation
  uses the existing audio envelope and works without an audio source.
- Set Effect mix to zero for dry output; palette and surface relief
  affect display, not the reaction state.

One named pass uses two half-resolution RGBA16F targets (about 7.9 MiB
at 1080p output, excluding capture and compositor). It takes one bounded
explicit finite-difference step per completed graph frame. The model
tag in the blue channel triggers reseeding when changing equations or
presets. No CUDA dependency, CPU readback or extra source is required.
Evolution is render-frame dependent; these are not physically timed
or accuracy-certified solutions. Pattern names indicate intended
aesthetics rather than validated biological reproduction.

## Reference and qualification

The three Gray–Scott F/k pairs are informed by
[pmontalb/TuringPatterns](https://github.com/pmontalb/TuringPatterns)
(MIT); the shader implements the published reaction equations independently,
without importing the upstream C++/CUDA solver. Gray–Scott: Pearson (1993);
Barkley (1991); FitzHugh (1961) / Nagumo (1962).

Run `scripts/verify-living-field.sh MODULE DATA` for a native libobs
render probe covering all five choices, temporal growth/wave motion,
pause/resume, dry output and opaque source alpha. This is Linux SDR
qualification, not proof of physical GPU performance, HDR, audio-driven
growth under real PCM, translucent inputs or other platforms.
