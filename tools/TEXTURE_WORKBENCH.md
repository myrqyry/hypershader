# Texture Workbench

Engine-independent, local texture authoring for hypershader and other renderers.
Inspired by [EmbarrassingMoment/RGBPackingTool](https://github.com/EmbarrassingMoment/RGBPackingTool)
(MIT). This implementation is independent; no Unreal Engine code, assets or dependencies
were imported.

## Desktop and headless

Requires Python 3.10+, NumPy and Pillow; optional PyQt6 for the desktop app.
Use an existing environment or a dedicated virtual environment:
```sh
python3 -m venv .venv-texture
.venv-texture/bin/python -m pip install numpy pillow PyQt6
.venv-texture/bin/python tools/texture_workbench.py
```

The desktop app exposes Pack, Unpack and Convert tabs. Choose up to four local
textures, independent source components, inversion or numeric constants;
auto-match the largest source by area or enter independent dimensions.
Preview the RGB composite or a single component, save reusable JSON jobs, inspect
uniform channels (unchecked by default), and unpack chosen channels. Processing
runs on a worker; previews are at most 384 pixels on the longest side but source
decoding may still allocate the original image.

The headless tool uses the same core:
```sh
python3 tools/texture_packing.py pack job.json
python3 tools/texture_packing.py inspect packed.png
python3 tools/texture_packing.py unpack packed.png ./material --preset ORM --channels RGB
python3 tools/texture_packing.py convert orm.png unity-mask.png --from ORM --to Unity-HDRP
```
Example job (paths are relative to the job):
```json
{
  "slots": {
    "R": {"path": "ambient-occlusion.png", "channel": "R"},
    "G": {"path": "smoothness.png", "channel": "R", "invert": true},
    "B": {"value": 0},
    "A": {"value": 1}
  },
  "size": [1024, 512],
  "precision": "u8",
  "output": "material_orm.png"
}
```
Omit size to use the largest input; constant-only jobs require size.
Missing RGB channels default to 0, alpha to 1. The selected channel is
resized with a box filter; no sRGB conversion or premultiplication is applied.
Grayscale inputs supply the same sample for every selected channel;
RGB has implicit opaque alpha, LA uses its luminance or alpha. PNG8 RGBA
preserves RGB beneath alpha zero. Signed float32 data is preserved in f32 output;
integer output rejects out-of-range samples rather than silently clipping.

| Precision | Packed output |
| --- | --- |
| u8 | RGBA PNG or NPY |
| u16 | uint16 NPY |
| f32 | float32 NPY or optional EXR |

Unpack outputs grayscale PNG8, grayscale PNG16, or float32 NPY as appropriate.
NPY is row-major H×W×4 for packed data and H×W for unpacked data, not an
OBS-ready image format. Input includes 8-bit ordinary image files, 16-bit
grayscale PNG and supported single-channel TIFF, and uint8/uint16/float32 NPY.
High-precision multichannel PNG/TIFF and compressed GPU formats are not
supported directly; convert to NPY first. Optional flat EXR support is described below. The limit is 16,384 per side and
16,777,216 pixels total. No existing output is replaced, including symlinks.
Individual files are atomically published; multi-file unpack is not transactional.
No remote requests, external model downloads or OBS frame-thread CPU work.

## Material conventions

Convert supports ORM, MRA, Unity HDRP and Unity URP; it preserves integer
precision and does not resize. Missing AO and detail default to white.
A conversion to a layout without a semantic channel discards that information.
Pack and Unpack also offer AUX naming (height/curvature/cavity/mask).
Presets in Pack label slots; the Convert tab actually remaps standard layouts.

## Live OBS source

Add **hypershader Source**, then choose **Texture Channel Pack**.
Channels 0–3 are red, green, blue and alpha output respectively. Each can use
an image or live OBS source. Source Component can select R/G/B/A,
black, white or luminance; inversion is per slot. Missing inputs are RGB zero,
alpha one. Output / Preview selects packed RGBA, opaque RGB or a grayscale
component. Input resolution differences are handled by normalized UV sampling.

The live source is a shader rendering through OBS's normal video pipeline,
not a bit-exact data interchange format: source alpha, compositing, color
space, GPU precision and downstream video conversion may change numerical data.
For lossless file interchange or high-precision data use the offline workbench.
No GPU timing or HDR/other-platform qualification is claimed.

## Verification

```sh
PYTHONDONTWRITEBYTECODE=1 python3 scripts/verify-texture-packing.py -v
QT_QPA_PLATFORM=offscreen PYTHONDONTWRITEBYTECODE=1 python3 scripts/verify-texture-workbench.py
scripts/verify-channel-pack.sh /path/to/hypershader.so
```
The native probe uses two real PNGs and an OBS video fixture with different
input sizes and verifies GPU-rendered pixels, component selection, inversion,
alpha preview and disconnection. It requires the normal isolated libobs test
environment, Pillow, xvfb and software OpenGL.

## HDR Color Lab and gradient editor

The fourth Workbench tab edits independent linear RGB, intensity (up to
65504) and alpha stops. Preview clamps only display values. Float32 NPY
or EXR export retains signed/above-one values and independent alpha.
EXR is optional: install OpenEXR >=3.5 in the same Python environment
(verified 3.5.5). Only single-part, flat origin-aligned scanline Y/RGB/RGBA
HALF/FLOAT input is accepted; output is finite float32 ZIP-compressed EXR.
No implicit color transform, alpha association, ICC conversion or external
asset download. Other EXR layouts must be explicitly converted first.

```sh
python3 tools/color_lab.py inspect image.exr --space scrgb --false-color scope.png
python3 tools/color_lab.py compare reference.npy candidate.npy --space linear709 --white-nits 203 --peak-nits 1000 --max-error-nits 2 --min-ssim .99
python3 tools/color_lab.py gradient stops.json gradient.exr --size 1024 32
python3 tools/color_lab.py residual native.npy low-input.npy low-output.npy corrected.npy --strength .8 --max-delta .2
python3 tools/color_lab.py cubemap panorama.exr cube --size 512 --format exr
```

Specify input encoding explicitly: srgb, linear709, scrgb (80 cd/m²
per unit), pq2020 or linear2020. Inputs are straight RGB(A); reference
white defaults to 203 nits, not display calibration. No inferred
transfer function or clipping of signed linear values. Diagnostics
report luminance distribution, negative RGB and reference-white exceedance
separately. Compare requires aligned same-size frames, reports numeric
error in nits, explicit-peak PSNR and Gaussian-window PQ-luma SSIM
(a supplementary metric, not HDR VMAF); threshold failure exits 1.
PQ metric clamps out-of-domain luminance and reports affected pixels.
This is an offline quality gate, not a render-thread instrument.

Gradient JSON is an array of strictly increasing stops spanning 0 to 1:
`{"position":0,"rgb":[1,0,0],"intensity":2,"alpha":0}`.
Each RGB component and alpha is 0–1; interpolate RGB and intensity
independently, then multiply. Residual accepts float32 aligned linear
RGB low-resolution input/output and RGB(A) native input. It adds the
bilinearly upsampled difference to the native RGB and preserves alpha.
No temporal alignment, depth guidance, automatic model selection or
quality/performance guarantee. Cubemap conversion uses longitude zero
at +X, increasing toward +Z, +Y up; top-origin px,nx,py,ny,pz,nz faces,
bilinear longitude wrap and pole-aware sampling. Face sets are not
transactional. The HDR tools do not perform lossy block compression or live OBS readback.

```sh
python3 scripts/verify-color-lab.py -v
QT_QPA_PLATFORM=offscreen python3 scripts/verify-texture-workbench.py
```

## Native compressed texture export

Use the **Compress** tab to turn a local 8-bit SDR image into a
single-level native BC1 or BC3 DDS texture. Choose opaque input for
BC1, or BC3 for graduated alpha. Both dimensions must be divisible
by four, at most 8192, with at most 16M pixels. No resize, implicit
HDR conversion, or output replacement. The encoder runs as a local
background Workbench job using installed ImageMagick (magick/convert).
A separate CLI exposes the same implementation:

```sh
python3 tools/block_texture.py original.png original.bc1.dds --format BC1
python3 tools/block_texture.py overlay.png overlay.bc3.dds --format BC3
```

The DDS header and exact size are validated before publication;
Pillow decodes the result to report RGB RMSE and maximum alpha error.
An existing destination is refused. Original input is never rewritten.
Output is a lossy artistic texture, not an exact-data or HDR codec.
See [native compressed image channels](../docs/compressed-image-channels.md).
The reported storage savings are block payload versus RGBA8, not
measured total GPU memory.

```sh
python3 scripts/verify-block-texture.py -v
QT_QPA_PLATFORM=offscreen python3 scripts/verify-texture-workbench.py
HS_ENCODE_FIXTURES=1 HS_GPU_TEST=1 scripts/verify-bc1-channel.sh /path/to/hypershader.so
```

The last check runs the real encoder and registered source on the
current display, with native sampled color/alpha and replacement tests.
