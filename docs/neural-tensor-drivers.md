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

## Diffusion FP32 providers

The same driver 14 also supports Sight Diffusion Latent Processor
and Diffusion Latent Denoiser sources, using their separate
sight_sd_tensor_read_v1 ABI. Select the source by UUID and enable
"Publish FP32 tensor to other plugins" on that source. The editor
selects Diffusion latent (FP32) automatically; four whole-tensor
descriptors and channel 0..3 RMS are available. No VAE decoder or
visible neural source is required. Upstream video encoder must render.
Existing MLVC tensor selectors 1..6 and saved bindings are unchanged.
Vendor SetModulation channel=7 identifies the separate FP32 provider,
number=0..7 (0..3 global metrics, 4..7 channels 0..3 RMS). Provider
type and selector must agree. Native provider metadata includes
both exact model/TAE hashes, continuity and capture/ready/expiry.
All float values checked finite and bounded ±64. No conversion to
MLVC dtype or assumption of semantic correspondence. The consumer
cache honors producer expiry as well as configured publication age.
One off-render-thread read per UUID/representation per cycle; same
400ms render-demand lease as other neural routes.

Real NVIDIA OpenGL + CUDA test: actual Sight encoder and headless
Rust processor publish FP32; HyperShader alone requests the stream,
two independent routes drive shader controls using channel 0/1 RMS.
Sample R/G 38/25 baseline, 132/122 active. Suppress first channel
restores R while G modulates; suppress both restores baseline,
resume, hide/idle, wake, disable and unchanged saved sliders pass.
Actual Qt editor on Mesa OpenGL + CUDA binds both routes (kind 7)
and passes same lifecycle test, sampled active R/G 128/127.
No neural decoder source in these tests. Existing native LCM
denoiser uses the identical FP32 producer ABI and was independently
qualified with a C consumer in Sight; no HyperShader-to-LCM-stage
specific host fixture in this checkpoint. No GPU texture upload,
external tensor replacement or learned adapter. Vendor code builds
but no live WebSocket roundtrip. No install/push.
Run existing scripts/verify-neural-tensor.sh with HYPER_NEURAL_SD=1
and absolute SIGHT_SD_LATENT_CONFIG. HYPER_NEURAL_QT=1 exercises
the actual Play dock, HYPER_NEURAL_DIRECT=1 uses native GL display.
Evidence /tmp/hs-sd-obs-red.log (old module baseline only, PASS=0),
/tmp/hs-sd-obs-green.log and /tmp/hs-sd-qt-obs.log.

Final regression: both headless and Qt builds, FP32/MLVC descriptor
unit and existing URL data-driver cache unit passed. Existing MLVC
Qt host fixture initially failed before any encode output with the
older direct-worker config and inherited library environment. Retried
with the established MLVC qualification launcher using absolute home
and exact private libs (rather than isolated fixture HOME); passed
NEURAL_UI bound=1 and NEURAL_SHADER ... PASS=1, live R/G 121/82.
No inference change or deadline relaxation. Logs
/tmp/hs-sd-mlvc-qt-regression.log and /tmp/hs-sd-mlvc-qt-retry.log.
Performance model unit and 3/3 render-control cache tests passed.
Full HyperShader suite not run. Sight's preceding 14/14 focused
regression passed; Sight HEAD db78aca, native MLVC 6e26a16,
experimental stable-diffusion extension 69be905 (reproducible patch
stored in Sight). Public diffusion ABI headers copied unchanged.
