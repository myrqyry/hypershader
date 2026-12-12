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

Use an operational Face Mesh tracking provider (native MediaPipe or compatible
Sight face geometry) for the first three. No valid face means exact passthrough.
Face surface coverage is geometric, not a semantic skin mask or true occlusion
segmentation. Porcelain protects strong detail with its color weights, not an
explicit eye/lip exclusion mask. The face-tracking path is single-face.
Soft Focus can be used without any tracking. Radius is specified in pixels
at 1080p with a quarter-scale floor on small inputs.

Verification: bash scripts/verify-beauty-gpu.sh tests the actual effect files
in libobs OpenGL using synthetic image, face coverage and cheek landmarks;
it checks exact dry/absent behavior, alpha preservation, locality, and a
filter-specific pixel response. The shipped catalog audit verifies real
HyperShader loading and missing-tracking fallback. These do not establish
live-camera cosmetics quality, tracking accuracy, HDR or other platforms.
