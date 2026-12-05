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

## Optional Sight-driven chemistry

On the same OBS source, add the desired Sight analysis filters before
Living Field: Subject Cutout (Original source), Depth Camera (Original
source/share depth), Spatial Motion (Original source/share motion).
Enable **Sight shared snapshots** in hypershader. Each producer must
satisfy the existing source-local ownership, freshness and geometry
contract; no additional inference model is loaded by Living Field.

In the Sight group:

- **Matte excitation** injects chemical activity into the subject,
  silhouette boundary or background. Boundary uses adjacent soft matte
  samples at simulation resolution. A missing matte adds no injection.
- **Near-depth excitation** weights injection toward near relative inverse
  depth, not metric distance. Missing depth adds no injection.
- **Motion excitation** injects on newly linked, confident motion
  snapshots. **Follow linked motion** additionally transports the
  previous chemical state in the backward-flow direction. The transport
  is nearest-cell, not continuous surface attachment or stabilization.
  Low confidence, low coverage, missing or repeated flow, broken
  predecessor links and certified content conflict do not drive motion.
  Outside-frame donors retain local history rather than wrap across
  the screen. Displacements over 0.2 UV are rejected for transport.
- **Visible region** independently clips the rendered effect to the
  subject or background. Missing matte returns the original image in
  either restricted mode; full frame keeps the ordinary effect.
  A valid empty matte is not treated as missing.

All strength controls default to zero, and full-frame output is the
default. Rate zero freezes chemical activity including motion transport.
Independent Sight snapshots are not frame-synchronized; the field is
screen-space and may leave residual patterns. There is no hand-landmark
or gesture classifier in this effect.

Controlled native shader tests verify localized subject/boundary/background
and near-depth injection, linked motion displacement and excitation,
missing/repeated/conflicting/low-confidence motion fallback, freeze and
clipping. A separate actual U2Net CUDA + OBS graph test verifies the
production matte reader, GPU borrow without private uploads, producer
disable returning dry output, and restoration. Depth and motion tests
use controlled maps, not live model-backed producers.

    scripts/verify-living-sight.sh
    scripts/verify-living-sight-native.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA U2NET_MODEL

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
