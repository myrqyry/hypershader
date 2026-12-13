# Beauty Studio

Choose a HyperShader Filter on a camera source, then the Beauty Studio
collection. These independently authored effects use only native shader
operations. No additional models, cloud services, or render-thread inference
are introduced.

| Filter | Controls | Behavior |
| --- | --- | --- |
| Porcelain | Strength, radius, detail protection | Nine-tap face-masked bilateral smoothing; strong color edges resist smoothing. |
| Complexion | Strength, redness threshold | Red-chroma reduction, approximately luminance preserving. |
| Rosewater | Strength, blush color, cheek spread | Feathered tint centered on landmarks 50 and 280; chroma change limited to available channel headroom. |
| Soft Focus | Strength, radius, highlight threshold | Nine-tap highlight diffusion across the image; no tracking required. |
| Lip Glaze | Strength, lip color, gloss | Feathered outer lip polygon with an excluded inner mouth polygon; tint and brightness-dependent sheen. |
| Lashline | Strength, liner color, line thickness | Upper eyelid polyline with skin-facing falloff, blink and narrow-eye attenuation. |
| Bright Eyes | Strength, shadow lift | Rotated under-eye ellipse; lifts darker tones without painting the eye interior in the geometric approximation. |
| Dewdrop | Strength, sheen, highlight start | Face-local luminance-selective sheen without changing dark shadows below the threshold. |
| Studio Light | Strength, signed key direction/strength, fill, warm/cool | Face-oriented tonal lighting with a soft gradient that follows the cheek axis. |
| Face Sculpt | Strength, signed eye size, nose width, cheek contour | Bounded interior inverse warps with an undeformed safety margin on both output and source samples; all shape controls default to zero. |

Use an operational Face Mesh tracking provider (native MediaPipe or compatible
Sight face geometry) for every filter except Soft Focus. No valid face means exact passthrough for tracked filters.
Face surface coverage is geometric, not a semantic skin mask or true occlusion
segmentation. Porcelain protects strong detail with its color weights, not an
explicit eye/lip exclusion mask. The face-tracking path is single-face.
Soft Focus can be used without any tracking. Radius is specified in pixels
at 1080p with a quarter-scale floor on small inputs.

Verification: bash scripts/verify-beauty-gpu.sh tests the actual effect files
in libobs OpenGL using synthetic image, face coverage, cheek, eye and lip landmarks;
it checks exact dry/absent behavior, alpha preservation, locality, and a
filter-specific pixel response, partial-alpha bounds, 90-degree landmark rotation, closed eyes and missing inner-lip landmarks. The shipped catalog audit verifies real
HyperShader loading and missing-tracking fallback. These do not establish
live-camera cosmetics quality, tracking accuracy, HDR or other platforms.

Lip Glaze, Lashline and Bright Eyes use the base 468-point topology and
need no iris model. The masks follow face geometry, not a semantic
makeup/teeth/skin segmentation or true occlusion detection. Dewdrop is
image-space tonal enhancement, not physical specular relighting.

Studio Light is an image-space tonal approximation, not physical lighting or
a shadow reconstruction. **Background preservation is a design requirement.** Face Sculpt intentionally
does not change the face silhouette or synthesize missing background. Do not
add jaw slimming, full-head resizing, or any deformation requiring background
resampling. Any future combined Beauty Studio filter must retain this policy. Positive eye/nose size expands
the selected region and negative values contract it. Cheek contour changes
the local cheek interior. All shape controls start at zero. The warp is bounded to half of a
face-relative safety margin. Both output and source coordinates require
nearly full coverage at sampled positions in their surrounding neighborhood;
otherwise the original pixel is returned. A regression protects an
undeformed band beside a cropped contour and a gap in the synthetic mask.
This is a geometric safeguard, not a guarantee against misaligned tracking
or unrecognized occlusion in real camera footage. Apply
geometry before landmark-based cosmetics where practical. Actual placement
depends on how the selected tracking provider aligns its input geometry.
Synthetic regressions cover both key directions, independent fill and warmth,
independent eye/nose/cheek warps, rotation, missing landmarks and alpha bounds.
