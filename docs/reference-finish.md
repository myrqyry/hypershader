# Reference Finish

An independent GPU finishing filter for an enhanced OBS source, inspired by
the preservation controls in 4x4-Tools-DLSS-5. It does not run an AI model,
import that project's code or depend on its proprietary runtime.

Select **Reference Finish** in hypershader. Bind **Aligned Original** to a
separate, unenhanced source with matching dimensions, framing, color space and
timing. Do not choose the filtered source or a scene that captures it again.
The filter checks dimensions, not temporal registration. A missing or
wrong-size original leaves the enhanced input unchanged.

- **Enhanced Image Mix:** blend from original to enhanced.
- **Preserve Original Color / Lighting / Texture:** independently attenuate
  chromatic, low-frequency luminance and high-frequency luminance changes.
  Separation Radius sets the spatial sampling distance in pixels.
- **Preserve Bright / Dark Areas:** attenuate the enhancement near the
  source's bright and dark luminance ranges.
- **Artifact Guard:** limit the magnitude of changes in locally flat areas.
- **Enhance Region:** whole image, inside or outside an optional aligned
  red-channel Selection Mask. A missing or wrong-size selected mask
  returns the original where the reference is valid.
- **Comparison:** Result, Original, amplified Difference or adjustable Wipe.

Default controls preserve the enhanced image. The filter leaves translucent
enhanced pixels and opaque pixels over a translucent reference unchanged.
It performs no geometric deformation. The sparse separation and artifact
guard are local heuristics, not semantic artifact detection or guaranteed
identity preservation. SDR native OBS filter behavior has been tested;
HDR, arbitrary color transforms and independently delayed live inputs
are not qualified.

## Native regression

Run `scripts/verify-reference-finish.sh /path/to/hypershader.so` with the
project's data directory (optional second argument). The isolated libobs
test loads the actual shader and binds two named input sources. It checks
missing/mismatched reference, neutral and dry behavior, color and lighting,
texture and radius, artifact guard, tone protection, mask modes, comparison,
and translucent passthrough. No additional model or CPU frame analysis.

For hardware qualification, set `HS_FINISH_CURRENT_DISPLAY=1` on an
existing suitable X11 graphics display. The same isolated probe passed
on Linux Mesa OpenGL and NVIDIA RTX 2070 SUPER OpenGL, including
translucent passthrough, mask/compare, and the 140/124 radius response.
No production OBS scene collection or settings were used.
