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
hypershader holds a producer reference and borrows the prepared texture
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
a map while hypershader renders, eight admissions/ninth refusal,
same texture/sequence, duplicate release and final zero active count.
See Sight docs/shared-gpu-map-v2.md for qualification and limitations.

## Multiple actual effect consumers (v2)

Enable **Allow downstream Sight maps (coordinates preserved)** on an
intervening hypershader filter only when its shader really preserves
the original image coordinates. Default off. This is the user's
explicit assertion, not shader-language analysis or an automatic proof;
never enable it for warps, flip, crop, displacement, scaling or other
coordinate-changing effects. Selecting another shader clears the
assertion; debug hot reload also clears it. Re-evaluate if editing a
shader externally at the same path. A bounded walk of actual enabled
render edges allows an asserted hypershader intermediary for GPU v2
only; the producer must still directly target the same parent. Unknown
links, revoked assertions, detached/reordered nodes fail closed.
The chain is rechecked at render time; original CPU semantics and
exclusive v1 direct-reader fallback remain unchanged.

SIGHT_TEST_EFFECT_CHAIN=1 on native matte/depth acceptance probes
exercises two actual hypershader instances on the same source with the
actual local model. RED old module could not borrow through first effect.
GREEN on NVIDIA OpenGL + CUDA: both actual consumers borrow, zero
private uploads on either, revocation stops downstream borrow while
upstream still renders, restoration resumes, active leases return to 0.
Matte shader-file replacement clears assertion. Existing token capacity,
pixel parity, topology, reparent, and Relight shadow/AO checks pass.
39/39 shipped shaders pass. Logs matte-effect-chain.log,
depth-effect-chain.log, chain-shaders.log on Windows AI-Storage
benchmarks/sight-u2net.6KD3EL/.

## Matched isolated scene timing

SIGHT_TEST_RENDER_BENCH=1 measures 100 captures of a private OBS scene
containing the fixture and one matte shader after 20 warmup captures.
Same 320x192 fixture, U2Net weights and hypershader build; alternate
pre-matte-lease Sight (CPU snapshot fallback) and current Sight (v2)
for three independent runs per mode. Capture elapsed time includes
graphics acquisition, draw, texture/staging allocation and synchronous
readback; not GPU timer, full streaming pipeline or production FPS.
All sampled frames valid. Median times in ms:
old 0.5086,0.4946,0.5778; shared 0.5109,0.5436,0.5562.
P95 old 2.5784,2.3691,3.0959; shared 2.6453,2.9327,2.3218.
Private uploads old 14,14,17; shared 0,0,0 (borrowed draws 162,164,163).
No measurable single-consumer speedup. Overlapping timing ranges,
and comparison uses two Sight builds rather than an isolated feature
toggle. Not a matched multi-effect benchmark. Logs scene-{legacy,shared}-{1,2,3}.log
on Windows AI-Storage. Actual multi-effect sharing reduces private
resource duplication; production frame-time impact remains unknown.

## Matched CPU/GPU preference and two-effect benchmark

Prefer shared GPU depth/matte maps (sight_prefer_gpu_maps) defaults on.
Disable for private CPU snapshot textures. Explicit coordinate
preservation assertions also permit downstream CPU depth/matte reads;
motion/text/tracking discovery is unchanged. CPU maps retain weak
producer identity and source geometry, revalidated against render edges
before draw. Changing the shader still revokes the coordinate assertion.
Native depth and matte two-effect switching passes; depth CPU downstream
uploads stop when the assertion is revoked, resume in shared mode.
Existing v2 reader capacity, exact map parity, topology, reparent, legacy
CPU and CPU geometry probes pass. Full Qt/frontend build, 39/39 shipped
shader render audit. Legacy retry needed explicit installed ORT runtime
path for archived Sight module; initial load failed without it.

SIGHT_TEST_MATCHED_CHAIN=1 on the matte probe: same model, modules,
two coordinate-preserving effects, 320x192 private scene and in-process
alternating CPU/shared modes (three pairs, 20 warmup, 60 paced captures
per phase). Same fixture output validated (difference threshold in
probe). CPU private uploads 46/46/44 = 136, shared producer 22/27/22 =
71 with zero private uploads. Median capture/readback times (ms) CPU
0.5474/0.7985/0.7162, shared 0.6614/0.8865/0.7279. No demonstrated
frame-time improvement. Includes graphics lock, allocation and
synchronous readback, not production streaming FPS. Initial unpaced
probe overcounted required upstream callbacks; corrected for same-tick
OBS reuse. Evidence Windows AI-Storage/benchmarks/sight-u2net.6KD3EL/
matched-two-effect-paced.log, depth-matched-switch.log,
matched-final-{matte,geometry,legacy-retry}.log, matched-shaders.log.
No production installation of this revision while OBS is running.
