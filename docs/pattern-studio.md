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

Master mix zero and all slots disabled are dry. A transparent texture
does not cut holes in the subject. The strongest effective mask
(mask × pattern alpha × opacity) wins, ties favor A then B then C.
An empty or transparent slot cannot block another. The diagnostic
matte views show key weights before opacity and texture alpha.
Shading is a bounded Rec.709 relative-luma approximation, not physical
surface recovery. The RGB matching distance is normalized color-component
distance; YCbCr chroma is not completely invariant to changes in brightness.

## Verification

Run from the repository with the actual native module:

    scripts/verify-shipped-shaders.sh /path/to/hypershader.so data filter.pattern_studio.effect

The fixture uses opaque and translucent red, green, blue and gray
zones plus two shades of red. Tests check exact dry and absent-input
pass-through, selected zones, feather and HSV matching, original alpha,
and transparent/half/opaque live texture responses. The native filter
captures premultiplied input in the tested SDR path and returns straight
RGB for the OBS blend. Both Qt and headless modules passed isolated
software OpenGL pixel tests. The physical GPU, HDR, alternative host
composition paths, installed GUI and non-Linux backends are not qualified.

## Continuation

Remaining from the source audit: independent ping-pong/zoom/orbit motion,
bounded host time, manual/beat phase, ROI and mask input, audio modulation,
more procedural/material styles, optional Sight depth/flow/matte,
layered overlap, color grading and sampling quality/performance tests.
Screen-space motion is not optical tracking. The original ShaderFilter
counterpart is a separate future port with a different host contract.
