# Source-local Sight subject mattes

hypershader consumes the existing Sight mask without running a second
segmentation model. Place one enabled Sight Subject Cutout on the same
source, upstream of hypershader, select a compatible U2Net model and
use Original source in Sight's Diagnostic view. Enable hypershader's
Sight shared-snapshot switch. The landmark channel does not select a
matte. Keep unrelated geometry-changing filters out of the analysis
chain; mismatched, ambiguous, disabled, detached, misordered or expired
producer data is rejected.

Native shaders receive an inference-resolution, temporally stabilized
mask in hs_segmentation. Check hs_sight_matte_present > 0.5 before sampling
the red channel at normalized source UV; otherwise preserve the original
image. An all-zero matte is valid when no foreground is detected.
Sight's GPU edge refinement and the native hypershader face-region mask
are separate from this shared mask. The original bridge uses a 750 ms
freshness limit. Independent analysis snapshots are not frame-synchronized.

See [shader authoring](../data/shaders/SHADERS.md),
[Original Instruments](original-instruments.md), and
[depth relighting](sight-relighting.md) for related input contracts.
The renderer and model-backed checks need compatible built modules and
local model fixtures; those assets are not bundled in the curated
distribution. See the README verification section for scope and caveats.

## Optional shared GPU matte v1

For a direct stateless U2Net analysis producer and a shader that consumes
only the matte texture/presence, the new optional sight_matte_gpu_provider_v1
prepares R8 maps on the producer tick, driven by render requests.
HyperShader holds a producer reference and borrows the prepared texture
only within the render; release and shader unbinding happen on every
return. No acquisition-time copy/upload. Cold or stale data is absent.
CPU geometry uniforms (bounds, center, coverage, presence), unsupported
model families, older modules and supported non-adjacent analysis chains
retain the existing CPU snapshot path. Unknown transforms are barriers.

Reproduce the real CUDA U2Net acceptance:
scripts/verify-sight-matte-gpu.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA U2NET_MODEL
Use SIGHT_TEST_MATTE_NATIVE=1 for existing native NVIDIA GL context,
SIGHT_TEST_MATTE_LEGACY=1 with pre-lease Sight, or
SIGHT_TEST_MATTE_GEOMETRY=1 to require CPU subject geometry fallback.

Final native tests: byte-identical R8 vs CPU, zero private uploads,
same-sequence lease reuse, cold no-upload, idle reclaim/recovery, nested
refusal, unknown intermediate barrier and same-size producer reparent,
disable/restore. Old producer and geometry fallbacks pass. Actual depth
Relight pairing remains green. 39/39 shipped shaders pass. Evidence
/tmp/hs-matte-gpu-final.log, /tmp/hs-depth-after-matte.log,
/tmp/hs-matte-gpu-legacy.log, /tmp/hs-matte-gpu-cpu-geometry.log,
/tmp/hs-matte-gpu-shipped.log. No measured scene speedup or claim of
general chain/multiple-consumer sharing. Sight companion documentation
docs/shared-matte-gpu.md includes NVIDIA profiling evidence.

## v2 shared readers

Prefer the optional tokenized sight_matte_gpu_provider_v2 for eligible
direct GPU-only consumers. Depth uses sight_depth_gpu_provider_v2.
The shared layout is src/interop/sight_gpu_map_v2.h. Up to eight
simultaneous graphics-scoped views, no extra copy/upload; token release
is producer-local and idempotent for invalid/already-released tokens.
Fallback to exclusive v1 or CPU snapshots is unchanged. No traversal of
unknown image transforms.

SIGHT_TEST_SHARED_READERS=1 on the real model acceptance scripts
requires v2 and exercises a separate native diagnostic reader holding
a map while HyperShader renders, eight admissions/ninth refusal,
same texture/sequence, duplicate release and final zero active count.
See Sight docs/shared-gpu-map-v2.md for qualification and limitations.
