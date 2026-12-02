# Natron-inspired compositing utilities

These independently implemented native GPU effects take inspiration from
[Natron OpenFX Misc](https://github.com/NatronGitHub/openfx-misc)'s Shuffle
and MatteMonitor concepts, plus HueCorrect, Despill and CornerPin. No upstream source code was copied.

- **Channel Shuffle**: independent RGB output routing from RGB, alpha,
  luminance, black or white; default identity. Mix zero is a bypass.
- **Matte Monitor**: grayscale source RGB, alpha or luminance inspection.
  Default alpha view and original alpha preservation; optional opaque
  diagnostic output shows transparent, partial and opaque pixels as black,
  gray and white, respectively, at full mix.

All five are single-pass SDR-oriented source filters, with no history, inference,
or additional texture slots. They are available in the native shader picker.

First-slice validation: the isolated libobs/OpenGL shipped-shader probe checks both
new effects against a known opaque RGB fixture: channel swap, blue-channel
grayscale, white constant/opaque alpha, preserved alpha, and exact zero-mix
bypass. Partial-alpha behavior and physical GPU performance remain unqualified.
The full 41-effect shipped catalog also passed in the isolated software OpenGL
renderer using the currently installed native module; all four release-source
unit tests passed.

Second slice:

- **Hue Correct**: circular hue selection with feathered boundaries, hue
  rotation, saturation and brightness; neutral by default.
- **Despill**: suppress green or blue channel excess over the stronger
  remaining channel; does not key out pixels.
- **Corner Pin**: inverse homography with normalized destination corners,
  transparent exterior and identity fallback for collapsed, flipped or
  non-convex quads. Default identity; adjust X/Y controls in the shader picker.

Focused software-OpenGL pixel probes passed: opaque matte ramp 0/128/255
with output alpha 255, preserved-alpha and bypass checks; green selection
350 pixels and unrelated red 1409 pixels, hue rotation; both despill
channels; affine and non-affine perspective pinning, invalid quad fallback.
Physical GPU timing, HDR and partially transparent color behavior beyond the
matte fixture remain unqualified. The full expanded 44-effect catalog passed
using the installed module in isolated software OpenGL; release inventory
unit tests passed 4/4.

Follow-up candidates, not implemented: bounded render-graph optimization,
interactive on-canvas handles and tracking integration. Frame Rot already
provides temporal ribbons and frame peel;
avoid duplicating those just to mirror Natron.


## Corner Pin vertex-stage optimization

Wolfram Language independently simplified the adjugate of the forward
homography: the symbolic inverse round-trip residual and all four
corner residuals were zero. Rather than adding a host-specific derived
uniform or performing the solve per fragment, the native vertex shader
computes homogeneous inverse coordinates at each sprite vertex.
These coordinates interpolate linearly over the OBS screen-space quad;
the fragment shader divides XY by W, retains the original denominator
guard, samples the source and blends alpha as before. Existing slider
names and modulation remain unchanged. No CPU readback or new runtime ABI.

The expanded independent trapezoid fixture checks 785 sample positions,
including exterior transparency, and identity/reapply behavior. Both
the original and optimized shader passed in isolated libobs/OpenGL.
The symbolic check and pixel tests establish correctness for the tested
paths, not a measured performance gain. Physical GPU timing and D3D
qualification remain open. A general host-side derived-uniform system
is still a separate proposal; this shader-stage pattern is reusable
without it.
