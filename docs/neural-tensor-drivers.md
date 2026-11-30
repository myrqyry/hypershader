# Sight neural tensor modulation

HyperShader's Play modulation editor supports **Sight · neural tensor**.
Select a Neural Video Decoder source from Sight, then select the tensor
that decoder is configured to publish. Select a numerical descriptor,
set depth and freshness, and Bind to any eligible float parameter.
No extra model or separate visual preview is required. Keep the upstream
Neural Video Encoder active so that new compressed frames exist.

Descriptors (native dense INT32 or FP16 values):
- Mean absolute: mean(abs(x)), mapped to v/(1+v).
- RMS: sqrt(mean(x*x)), mapped to v/(1+v).
- Nonzero fraction: count(x != 0)/count(x).
- Signed mean: 0.5 + 0.5*mean(x)/(1+abs(mean(x))).
- Channel 0..95 RMS: same bounded RMS for a single CHW channel.
  A channel outside the actual tensor's shape is unavailable, not zero.

These are numerical signals, not semantic labels or image-space motion.
Magnitude mappings have a fixed soft saturation, not frame-adaptive
normalization. All produce [0,1]; the route adds signal * depth *
parameter range to the saved slider and clamps to the declared limits.
A valid zero is distinct from missing data. Missing, mismatched,
nonfinite or stale samples fall back to the saved slider.

The existing worker-driven data driver polls each unique decoder UUID
and tensor kind once per cycle (100 ms plus processing time). It uses
one lazily allocated 2 MiB scratch buffer, checks the public
sight_tensor_v1 ABI/version, model SHA256 syntax, dimensions, type,
byte counts and finite values, and computes requested descriptors.
No tensor bytes or OBS provider calls on the render thread. Graph
passes consume the same cached scalar snapshot; up to eight existing
independent parameter routes. No shader setting mutation. The cache
uses producer publication age and a per-route freshness of 100–1000 ms.
No assumption that a particular channel means the same thing across
models; UUID and kind are explicit and numerical descriptors do not
require a fixed bundle hash. The ABI does not claim semantic compatibility.

Recent rendering is required for neural polling: a 400 ms render
demand lease expires when the consumer stops rendering. This stops
provider requests, allowing the Sight decoder to unload at its own
idle timeout. Other URL Source routes preserve their existing behavior.
There is no global cross-instance polling deduplication. This is a
low-rate scalar modulation path, not audio-rate or frame-exact tensor
transport, GPU texture upload, or model-to-model latent replacement.

Vendor SetModulation: driver 14, providerUuid of the Sight decoder,
channel 1..6 (tensor kind), number 0 mean absolute, 1 RMS, 2 nonzero
fraction, 3 signed mean, 4..99 channel 0..95 RMS. Depth 0..1, ageMs
clamped to 100..1000. Saved internal channel is zero-based. Existing
driver IDs 0..13 are unchanged.

Verification uses scripts/verify-neural-tensor.sh with the actual
HyperShader and Sight module paths and Sight data directory.
Set SIGHT_MLVC_CONFIG to an absolute trusted configuration with the
updated selective-export worker; if the launcher uses HOME, provide
one that does not depend on HOME because the fixture isolates it.
Set HYPER_NEURAL_DIRECT=1 and DISPLAY for native NVIDIA OpenGL;
HYPER_NEURAL_QT=1 builds the actual Play dock editor harness and
binds two routes through its source/tensor/descriptor pickers.
Default is Xvfb (Mesa GL with real CUDA MLVC inference).
The script preserves its evidence directory and rejects real shader
compilation/draw failures. Real test uses an alternating 640x360
pattern, MLVC 320x180, an offscreen decoder publishing residual y0,
two distinct controls from RMS and nonzero fraction, full suppression,
clean recovery, pause and decoder PID eviction, wake, disable and
unchanged base slider settings. Initial harness needed a UV-dependent
probe shader for NVIDIA and absolute MLVC worker path under isolated
HOME; initial idle test exposed continued polling before demand gating.
Qt frontend callback warnings can occur in the standalone libobs
harness (not a full OBS frontend). No deployment or platform promise.

Final local acceptance on 2026-11-29: native unit, existing URL
data-driver deduplication/cache unit, performance model unit and
render-control-cache tests (3/3) passed. Headless and Qt builds passed.
Two actual separate modules tested end to end. NVIDIA OpenGL/CUDA
headless fixture baseline R/G 38/25, live 120/81, suppressed base,
resumed, idle eviction, wake, disabled fallback and saved sliders
all passed. Mesa OpenGL/CUDA Qt Play editor bound both routes,
live 176/133, same lifecycle assertions passed. These are sampled
pixel values, not general signal magnitude benchmarks. Test logs
/tmp/hs-neural-review-obs.log and /tmp/hs-neural-review-qt-obs.log.
Full HyperShader regression suite and physical camera/sustained
GPU load were not run. Vendor route code builds; no new WebSocket
host roundtrip was run. No install, push or new runtime duplication.

Continuation: ~/loam/hypershader-source-graphs (current graph
development branch); build dirs /tmp/hs-scope-headless-build and
/tmp/hs-audit-qt-build. Sight e16287b, libmlvc 6e26a16. Trusted
local test config ~/loam/.cache/mlvc-qualification/sight-neural-interop-test.json
points to the current native development worker and existing
runtime-904c3e5 bundle. Set LD_LIBRARY_PATH to the private lib
directory plus the existing Sight host loader dependencies as in
Sight docs/mlvc-qualification.md. Public ABI header copied unchanged.
Next: actual neural channel texture upload (not rendered preview
pixels), temporal descriptors with continuity reset, or explicit
model-identified residual processor/decoder orchestration. A learned
cross-model adapter requires paired training/validation, not a
shape-only conversion.
