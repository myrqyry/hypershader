# Natron-inspired compositing utilities

These independently implemented native GPU effects take inspiration from
[Natron OpenFX Misc](https://github.com/NatronGitHub/openfx-misc)'s Shuffle
and MatteMonitor concepts. No upstream source code was copied.

- **Channel Shuffle**: independent RGB output routing from RGB, alpha,
  luminance, black or white; default identity. Mix zero is a bypass.
- **Matte Monitor**: grayscale source RGB, alpha or luminance inspection.
  Default alpha view. Retains the original alpha, so transparent areas remain
  transparent; this is not an opaque diagnostic projector.

Both are single-pass SDR-oriented source filters, with no history, inference,
or additional texture slots. They are available in the native shader picker.

Validation: the isolated libobs/OpenGL shipped-shader probe checks both
new effects against a known opaque RGB fixture: channel swap, blue-channel
grayscale, white constant/opaque alpha, preserved alpha, and exact zero-mix
bypass. Partial-alpha behavior and physical GPU performance remain unqualified.
The full 41-effect shipped catalog also passed in the isolated software OpenGL
renderer using the currently installed native module; all four release-source
unit tests passed.

Follow-up candidates, not implemented: opaque alpha diagnostic view,
hue-selective correction, despill, corner pin, and bounded render-graph
optimization. Frame Rot already provides temporal ribbons and frame peel;
avoid duplicating those just to mirror Natron.
