# Pattern Studio

A native, independently authored hypershader filter for screen-space
color-selective retexturing. Inspired by the behavior of the supplied
three-zone colormap shader and its audit; no imported shader code or external
assets are bundled.

## Setup

1. Add a hypershader filter to an OBS source and select Pattern Studio.
2. Enable Pattern A, B or C. Pick the target color. Choose RGB, YCbCr
   chroma-only or HSV key space for all slots; HSV uses circular hue distance
   and reduced value weight, not three independent tolerance sliders.
3. Use the per-slot matte preview and tune Threshold and Feather. Set
   the final Output preview when finished.
4. Choose Solid, Checkerboard, Stripes, Polka dots or Live texture.
   A/B/C correspond to Texture Input 0/1/2. Set the input to an image file
   or another OBS source. Missing texture passes through. Choose the
   texture alpha convention for its producer; premultiplied is the default.
5. Set Tint, Dark color, Opacity, Preserve shading and blend mode. Dark
   color only affects procedural fills. Optional dark-line protection
   uses a luminance gate, not an edge detector.
6. Adjust tiles per source height, independent X/Y scroll (tiles/s),
   static angle and spin (turns/s). Tile and mirror use native hardware
   addressing, Point tile uses nearest sampling, Clamp extends edge
   pixels. Aspect-correct coordinates use the input dimensions. Clamp
   does not implement contain/cover; it is a sampler address mode.

## Composable motion

Each slot has its own Motion group. Static offsets, continuous scroll
and spin, eased ping-pong X/Y travel, circular orbit and zoom can all
run simultaneously. Orbit/travel use square tile units, so a non-square
live texture does not turn the orbit into an ellipse. Zoom increase is
relative to the base scale (1 + amount at the peak); zero amounts leave
the corresponding transform neutral. The per-slot cycle phase offsets
ping-pong, zoom and orbit together. Easing affects ping-pong and zoom,
not circular orbit.

Choose the global Motion clock:

- **Elapsed time:** existing host time and independent motion rates.
- **Manual time:** scrub a fixed time in seconds for deterministic
  previews or external automation.
- **Musical beat / bar:** use native beat or four-beat bar phase when
  confidence is nonzero. Each slot selects 1–8 whole cycles per beat/bar
  for orbit, ping-pong and zoom; orbit direction follows the sign of its
  frequency control. The Hz magnitudes apply only to elapsed/manual time.
  Enable **Follow Timeline musical clock** for exact Timeline transport
  rather than estimated audio tempo. If the phase becomes unavailable,
  periodic motion falls back to manual time. Continuous scroll and spin
  use the manual time setting in musical modes, so they remain fixed
  unless that value is changed.

Checkerboard translation repeats after two tiles, as does mirrored
texture addressing; other repeating patterns wrap after one. Clamp
does not wrap. Only uniform translation is reduced modulo the repeat
period; spatial UV derivatives are left continuous. The elapsed-time
input is still a float, so precision after sufficiently long sessions
remains a host-clock limitation.

Master mix zero and all slots disabled are dry. A transparent texture
does not cut holes in the subject. The strongest effective mask
(mask × pattern alpha × opacity) wins, ties favor A then B then C.
An empty or transparent slot cannot block another. The diagnostic
matte views show key weights before opacity and texture alpha.
Shading is a bounded Rec.709 relative-luma approximation, not physical
surface recovery. The RGB matching distance is normalized color-component
distance; YCbCr chroma is not completely invariant to changes in brightness.

## Pattern Studio: Living

Select the separate **Pattern Studio: Living** filter for persistent
materials without changing the original single-pass effect or saved
source-mode indices. All existing controls and source options remain.
Each slot can additionally select Living coral, Living cells, Living
labyrinth, Living spirals or Living nerve pulses. The first three use
Gray–Scott parameters; the others use Barkley and FitzHugh–Nagumo.
The three fields have separate persistent storage and seed salts,
growth rate, audio excitation and seed spacing. Existing tint/accent,
opacity, keying, blending and motion controls apply to these fields
in tiled material UV space, not to the chemistry itself.

Each active living slot steps once per successful graph render.
Growth zero freezes that slot. Master mix zero freezes evolution and
returns dry output; switching chemistry or disabling and re-enabling
a slot reseeds it, as does native history reset/resize. Seed spacing
changes initialization and the shape of audio injection. The manual
and musical clock control texture motion, not chemical time. The
simulation can settle; it is not guaranteed to animate indefinitely
without an excitation signal.

The opt-in variant reserves three pairs of quarter-resolution RGBA16F
textures (about 5.9 MiB at 1080p, before host reserve) even for inactive
slots. Inactive slots output neutral state without neighbor sampling.
The original Pattern Studio remains single-pass. There is no extra
CUDA dependency, external source, CPU readback or inference model.
This is screen-space retexturing, not surface tracking.

The variant is generated from the ordinary filter to preserve its
existing keying, compositing and motion logic. After editing the
ordinary effect or the generator, run:

    python3 scripts/generate-pattern-studio-living.py
    python3 scripts/generate-pattern-studio-living.py --check

Refresh both affected release pins as applicable. CI verifies that the
checked-in variant matches the generator.

## Verification

Run from the repository with the actual native module:

    scripts/verify-shipped-shaders.sh /path/to/hypershader.so data filter.pattern_studio.effect
    scripts/verify-shipped-shaders.sh /path/to/hypershader.so data filter.pattern_studio_living.effect

The fixture uses opaque and translucent red, green, blue and gray
zones plus two shades of red. Tests check exact dry and absent-input
pass-through, selected zones, feather and HSV matching, original alpha,
and transparent/half/opaque live texture responses. Deterministic manual
motion checks isolate orbit, travel, zoom and spin, combined motion,
checkerboard periodicity and unaffected source pixels. A separate real
OBS Timeline transport test verifies beat/bar seek, pause, wrap and
stale-clock fallback/recovery.

    scripts/verify-timeline-transport.sh /path/to/hypershader.so /path/to/timeline.so /path/to/timeline/data

The Living variant runs the same legacy tests plus five chemistry choices,
three independently evolving zones, independent freeze, exact pause/dry,
untouched gray pixels and source-alpha preservation. Actual PCM-driven
excitation and physical GPU performance are not yet qualified.

The native filter
captures premultiplied input in the tested SDR path and returns straight
RGB for the OBS blend. Both Qt and headless modules passed isolated
software OpenGL pixel tests. The physical GPU, HDR, alternative host
composition paths, installed GUI and non-Linux backends are not qualified.

## Continuation

Remaining from the source audit: bounded host time, ROI and mask input,
energy-driven audio modulation,
more procedural/material styles, optional Sight depth/flow/matte,
layered overlap, color grading and sampling quality/performance tests.
Screen-space motion is not optical tracking. The original ShaderFilter
counterpart is a separate future port with a different host contract.
