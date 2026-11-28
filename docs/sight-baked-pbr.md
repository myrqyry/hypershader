# Sight: Baked PBR

A separate native filter, `root/filter.sight_baked_pbr.effect`, applies a
verified local HypBR material to Sight's semantic categories. It does not
change the existing nine-style Semantic Materials effect or its saved settings.

## Use

1. Configure Sight semantic analysis on the original camera/image source.
   Optional analysis-only depth, subject matte and linked optical flow
   producers must operate on the same source before hypershader.
2. Select **Sight: Baked PBR**, enable the shared Sight snapshot consumer,
   then open Play → **HypBR material → Browse materials…**. Select a
   bundled material or open a local `material.json` next to its packed
   `atlas.png` and three source maps. After validation, click **Use material**.
   For non-Qt builds or direct texture selection, set **Texture Input 0**
   to Image File and select the packed atlas manually.
3. Set category IDs (A, B, C in priority order, -1 disables a slot), tint
   (white retains baked color) and mix. All three categories share the same
   material with a legacy single-row atlas; alternatively build a three-row
   atlas in Play to give A, B and C independent materials. Tile Repeat controls screen-space repeat;
   Normal Detail and Relight Strength control the texture-light response.
4. Persistent Surface Coordinates defaults to full lock when a linked
   flow-derived coordinate field exists. Coordinate offset/confidence views
   help diagnose tracking; fallback uses region-local coordinates. Depth
   and optional matte clipping reuse the same semantic helper contracts.

## Atlas

OBS/libobs supports eight simultaneous texture bindings. The existing
Semantic Materials shader already consumes eight, so attaching three new
map textures was rejected after a native probe logged GL_INVALID_ENUM.
This dedicated variant uses exactly eight: image, semantic mask/bounds/meta,
depth, matte, persistent UV and one atlas. Instantaneous flow deformation
is not an additional sampler; the host still transports persistent UVs
with linked flow. The original effect stays byte-identical.

The bundled atlas packs 512px albedo (sRGB), normal (OpenGL +Y) and linear
ORM (R=AO/G=roughness/B=metallic) horizontally, each with a one-pixel
periodic gutter on every side. Dimensions are 3*(N+2) by (N+2). The
shader repeats inside each subimage instead of sampling adjacent maps.
The host's actual image dimensions are used to reject missing or
wrong-shaped atlases. This is an offline generated layout, not an
additional image-decoding path or CPU processing on the render thread.

Generate a verified material bundle using the Sand3D Studio baker and then
pack it with Python + Pillow (e.g. the installed HypBR environment):

```sh
python scripts/pack-hypbr-atlas.py /path/to/bundle /path/to/bundle/atlas.png
```

The packer checks the pinned engine, receipt QA, source dimensions and
SHA-256 for all three maps; refuses overwrite. Supported resolutions are
512/1024/2048. The latter two have layout support but only 512 has native
render qualification. Bundled source maps and material receipt are from
HypBR commit 83a0cb859ad03324185632019402ba01ba31f242 (MIT; license included).
No external generation service or runtime Python required.

## Local material browser

The browser lists up to 64 installed material directories with a local
`material.json`. It can also open a manifest in an explicitly chosen
external bundle; no remote catalog, download, generation or asset copy
is performed. The initial bundled catalog contains Classic Red Brick.
The selected bundle is verified on a worker thread before it can be
applied. Preview is derived from the checked atlas's albedo rather than
an unverified preview file. Resolution and physical tile dimensions are
displayed as information, not automatically applied to the screen-space
tile-repeat control.

The loader accepts the packer's pinned HypBR schema 1/engine revision,
passed verification receipt, safe recipe ID, supported map size and
normal/ORM/color-space conventions. It verifies SHA-256 of the three
used source maps and compares every RGB atlas texel (including periodic
gutters) to those decoded maps. It rejects missing or wrong-sized PNGs,
alpha-bearing atlases, symlinked bundle files and malformed or oversized
inputs. Manifest reads are capped at 256 KiB, each PNG at 64 MiB and
decoded dimensions at the supported sizes. Height and preview files are
not required or verified by this loader because they are not consumed.
The receipt is not a signed proof of provenance or material quality.

Only the current, ready Baked PBR instance receives the selected atlas,
through the existing channel0 image-file setting. Cancel, removal,
selection/revision changes or conflicting input edits cannot apply to a
different source. The chosen path persists in OBS settings; keep the
bundle at that path. Validation is a selection-time check, not a
continuous integrity monitor, so later external file edits or moves are
not covered. The old manual texture path remains available. The browser
does not change shader math or render callbacks; applying still uses
OBS's existing image decode/upload path, which can incur a one-time
load cost. Worker validation is asynchronous; cancel discards its result,
and teardown joins any outstanding bounded validation job.

Run `scripts/verify-hypbr-browser.sh MODULE DATA` for the manifest tests,
isolated native Play dialog (bundled selection, external manifest picker,
cancellation, target and input conflict guards, saved path and actual
texture sampling), and the Baked PBR native shader pixel test. Synthetic
1024/2048 bundles validate the layout and loader but do not qualify
native rendering at those resolutions. Linux Qt6/Mesa qualification;
other OS/native file dialog backends and physical GPU load latency remain
unmeasured.

## Three-material atlas

In Play, choose **Build three-material atlas…**. Select a verified local or
bundled material, select row A, B or C, and assign it. Repeat for all three
rows, then click **Build and use atlas**. The same material may be reused
for more than one row; unused category slots can be assigned any verified
material. Select another bundle and reassign a row to replace it before
building. To change the common resolution, start a new composition.

The layout is three columns (albedo, normal, ORM) by three rows (A, B, C).
All nine maps have the existing one-pixel repeat gutters. Bundles must
share a 512 or 1024 px map size, giving a 1542×1542 or 3078×3078 texture.
No map is resized or resampled. The compositor copies the decoded,
already-verified atlas rows on its worker thread; it does not reopen source
maps after validation. A single 2048 px material remains supported;
three 2048 px materials or mixed resolutions are intentionally rejected
to bound memory and avoid implicit resampling.

The native shader recognizes the three-row layout from actual input
dimensions. Category routing keeps the existing A > B > C priority,
tints, mixes, shared lighting/tiling controls, depth, matte and surface
locking. Old 3:1 single-row atlases still use row zero for every category.
Malformed two-row or unsupported layouts bypass. Manual texture selection
of a correctly packed three-row image also works without Qt. Exactly eight
shader samplers remain in use; the selected row only changes coordinates
within the existing atlas sampler.

Composition writes a content-addressed PNG atomically to the plugin's
per-user material-atlases configuration directory. An identical encoded
atlas reuses the same file; an altered existing cache entry is rejected
rather than overwritten. The file is self-contained, so the original
bundles are not needed to render after composition. The saved OBS texture
path must remain accessible. Assignment labels are session-local; to
edit the material combination, build a replacement atlas. There is no
automatic deletion or eviction: existing scenes may refer to old atlas
files. Cancel or target conflict after a composition starts may leave
an unused cache file, but does not change the filter. The existing
texture decode/upload on apply is unchanged.

Maximum RGBA8 texture payload (excluding driver overhead) is about 9.1
MiB at 512 and 36.1 MiB at 1024. Native tests exercise both sizes,
independent region colors, overlap priority, malformed layout bypass,
and lit output matching each standalone row with different normal and
ORM maps. The real Play dialog validates and packs three separate
bundles, checks all three rows pixel-for-pixel, persists the native
texture binding and samples the actual texture. Test-only fixture
materials are not shipped. This is Linux Mesa software-rendering
qualification, not a hardware load-latency or cross-platform benchmark.

## Boundaries

This is screen-space approximate material relighting, not metric 3D
reconstruction or a complete physically based BRDF/IBL renderer. Region
routing follows the existing Sight semantic bounds and mask, not precise
per-instance geometry. Missing semantic analysis or wrong-shaped atlas
passes through exactly (except explicit coordinate diagnostic view).
Source alpha is preserved. Depth and matte are optional. One atlas per
filter (single material or three material rows); no online catalog, displacement,
per-frame synthesis or timing benchmark.

## Verification

- `python scripts/test-pack-hypbr-atlas.py` (Pillow environment): byte-identical
  actual source interiors, periodic gutters, atlas reproducibility,
  overwrite and corrupt input rejection.
- `scripts/verify-sight-interop.sh` includes the direct libobs shader probe
  with the actual baked PNG and controlled semantic, depth, matte and
  persistent coordinate textures. Dedicated probe passed all six checks,
  with zero GL errors on Mesa llvmpipe.
- `scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data`:
  37/37 actual native loader checks passed, including new filter, single
  texture input visibility and missing-Sight pass-through; zero GL_INVALID_ENUM.
  This is not a live-camera model inference qualification or proof of
  frame-rate performance on other graphics backends.
