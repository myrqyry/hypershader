# Persistent surface GPU transport

The native shader API retains its 32x18 RGBA32F field:
RG = reference UV minus current UV, B = current confidence, A = 0.
Only shaders declaring the persistent surface input or presence flag
request it. Ordinary flow consumers do not run this GPU pass.

The existing compact flow texture is uploaded once per new publication.
The graphics-owned transport ping-pongs two RGBA32F render targets,
using the actual predecessor sequence and matching source geometry to
decide whether to chain or seed. Confidence-weighted bilinear
interpolation uses four explicit point samples; it preserves the
previous CPU reference algorithm including its low-confidence behavior.
An optional depth comparison uses two R8 32x18 uploads when distinct,
dimension-compatible observations exist. The original coarse CPU depth
sampling is retained; advection and rejection are evaluated in the
GPU shader. No transported field upload, staging readback or explicit
GPU fence wait is performed in production.

Duplicate sequence reads do not dispatch a pass. A gap or incompatible
source geometry reseeds. Invalid/temporarily unavailable input hides
the output; a matching linked publication can resume the old chain.
Disable, inactivity, effect replacement and Reset History invalidate
the logical history. Legacy providers without predecessor metadata
retain instantaneous flow but do not expose persistent coordinates.
A failed GPU pass invalidates history instead of returning stale data.
A missing or uncompileable internal shader disables this feature for
that instance (recreate the instance after repairing the asset).

GPU payload per requested instance: two 32x18 RGBA32F surfaces,
18,432 bytes total, plus optional two R8 depth textures, 1,152 bytes.
This is 19,584 bytes (19.125 KiB) at maximum, excluding driver,
effect and existing flow/depth texture overhead. The small compatible
surfaces are retained on reset, freed at destruction. The extra
pass runs in the existing graphics context during publication
processing; first-use shader compilation and allocation can incur
driver cost. No physical-GPU speedup or frame-time bound is claimed.

Qualification:
- Original CPU transport retained as test reference only.
- Native libobs OpenGL/llvmpipe GPU parity across 24 steps (13,824
  texels), with varied confidence, fractional motion, warped depth
  discontinuities, skipped sequences, size changes and missing depth:
  maximum component error 0.00000006. Test-only GPU readback.
- Actual HyperShader filter and BufferA/BufferB/Draw controlled linked
  provider fixtures: seed, signed displacement, accumulation, duplicate,
  gap, weak confidence, temporary loss, reacquisition, Reset History,
  resumed motion and producer disable; older unlinked provider neutral.
- Real Sight optical flow from a generated translated textured image:
  5 pixels right and 3 up at 320x180 produced RG bytes 112,144 and
  confidence 253 in the native HyperShader probe. Retained coordinates
  and provider removal passed. Existing real flow warp/echo/sparks
  regression, Sight motion tests and Qt/non-Qt builds also pass.

This is still approximate screen-space transport, not object-specific
UV unwrapping, metric geometry, or reconstruction behind occluders.
The fixed 32x18 field is deliberately unchanged; long-term drift,
poor texture, missed observations and independently timed depth can
limit attachment. Physical GPU, live camera and cross-platform
qualification remain open.
