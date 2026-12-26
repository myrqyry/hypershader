# Anime4K — native trained CNN processing

This integration runs three original trained small Anime4K models on
the OBS graphics device. Unlike the independent Cel Atelier effects,
these use the actual upstream convolution weights. No model download,
ONNX runtime, Rust/wgpu sidecar, CPU readback or CPU inference is needed.

## Use

- In an ordinary hypershader video filter, choose **Anime4K - Restore
  CNN (S)** for restoration at the existing dimensions.
- Choose **Anime4K - Restore Soft CNN (S)** for the upstream soft
  restoration variant. Restoration Mix zero is exact dry passthrough.
- In OBS's video-filter menu add **hypershader: Anime4K 2x (S)** to
  a low-resolution source. It doubles both source dimensions: e.g.
  640×360 to 1280×720. Its mix zero retains the doubled dimensions
  and uses bilinear scaling, not a same-size bypass.

The dedicated scaler accepts SDR inputs up to 2,073,600 pixels, with
neither axis above 1920 pixels. This includes 1920×1080 landscape,
1080×1920 portrait and 1440×1440 square inputs; 2× output dimensions
follow the source orientation. Larger or unsupported color-space inputs
bypass at original dimensions.
The mix slider controls the learned reconstruction, not output size.
The filter's Properties show the current source dimensions, expected
output size, or the reason it will bypass. Reopen Properties if the
source's dimensions or color space change while the dialog is open.
Put the scaler on a low-resolution source before unnecessary scene
scaling. No claim of improved photographic detail, 4K frame rate,
HDR fidelity or Windows/macOS runtime qualification.

## Implementation

The v4.0 Restore and Restore Soft small models use three transient
RGBA32F feature stages followed by the final residual convolution.
The named-pass planner can reuse the first allocation for the third
stage; values are signed and must not be clamped to normalized color
between layers. The v3.2 Upscale x2 small network uses four convolutions
at input resolution and the original depth-to-space channel order,
adding the selected learned residual to bilinear RGB at doubled size.
The scaler owns two alternating RGBA32F targets plus RGBA input capture.
It uses a separate native source filter rather than changing existing
same-size graph semantics.

For the scaler, input capture and feature surfaces are accounted at
36 bytes per input pixel (4+16+16), and a shared 256 MiB logical
allocation cap applies across scaler instances. This excludes driver
overhead, OBS output targets and unrelated plugin allocations. When
feature allocation is denied it attempts ordinary bilinear scaling;
zero mix releases the two feature surfaces and avoids the convolutions.
Transient graph restoration is subject to the existing graph budget;
its mix-zero path still schedules the named feature stages.

These operations submit GPU draws from the render callback; no
synchronous CPU pixel readback occurs in production. Heavy effects may
still exhaust the frame budget. The independent native readback tests
are intentionally synchronous and are not performance measurements.
For both restoration and upscaling the source RGB is unassociated
before processing, and translucent output pixels retain the dry
appearance rather than applying learned color changes. The scaler's
dry reference is bilinear coverage and color, not a nearest-neighbor
alpha mask. The models operate on SDR encoded RGB.

## Provenance and reproducibility

The exact MIT-licensed original GLSL blobs are pinned in
[vendor/anime4k-reference](../vendor/anime4k-reference/README.md).
The generator validates the original git blob IDs, parses the small
CNN hook structure and emits the OBS effects, with original license
notices. Explicit column-weight vector products preserve GLSL matrix
ordering without relying on HLSL/GLSL transposition conventions.
The CPU oracle separately accumulates each convolution component.

    python3 scripts/generate-anime4k.py --check
    scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.anime4k_restore.effect
    scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.anime4k_soft.effect
    scripts/verify-anime4k-upscale.sh /path/to/hypershader.so /path/to/data

The first two tests use native graph execution and compare the
8-bit readback to a scalar convolution reference on the same captured
fixture. The third checks output dimensions, depth-to-space numerical
agreement, bilinear mix-zero and translucent passthrough. The test
uses 160×96 and 96×160 inputs, each doubled in both axes. The generator
and upscale probe are wired into the native pinned-SDK catalog CI path; hosted
execution is pending. The upscale probe exercises actual landscape and
portrait frames, plus landscape, portrait, square and out-of-budget
dimension boundaries. Large-frame latency, allocation-failure stress
and full catalog are not yet qualified.

This is not the full Anime4K-wgpu library. Other CNN sizes, auxiliary
passes, six preset chains, and direct WebGPU integration in Sight,
EmuLens or Lil Local are still separate work.
