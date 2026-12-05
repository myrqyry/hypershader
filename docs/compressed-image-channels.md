# Optional native compressed image channels

In a shader's existing image-channel file picker, choose **BC1 / BC3 compressed
texture** and a local `.bc1.dds` or `.bc3.dds` file. This is an explicit format selection,
not automatic compression of PNGs, GIFs, OBS sources, procedural data, or
other DDS files. Other file names continue through the existing OBS decoder.

The native worker reads the bounded legacy DDS header and BC1 (DXT1) or BC3 (DXT5)
blocks off the graphics thread. The existing latest-wins upload path
creates a static `GS_DXT1` or `GS_DXT5` texture using public libobs APIs. No intermediate
RGBA decode, runtime GPU encoder, readback, or new dependency. Invalid
files and failed GPU allocation retain the prior valid channel; clearing
or switching channel type releases it as before.

Supported profile: two-dimensional single-level DXT1 or DXT5 (suffix must match header), both dimensions
multiples of four from 4 to 8192, at most 16,777,216 pixels, exact base
payload size, no DX10 header, cube maps, volumes, or mip chains. Use
ordinary top-to-bottom image orientation for OBS. DXT1 may have
one-bit transparency; BC3 retains interpolated 8-bit alpha endpoints,
with lossy block approximation. Neither is suitable for exact data/ID buffers or HDR. The existing shader sampling convention
is unchanged (not a separate sRGB conversion path). For example, using
an existing local ImageMagick installation:

```sh
convert original.png -define dds:compression=dxt1 -define dds:mipmaps=0 original.bc1.dds
convert original.png -define dds:compression=dxt5 -define dds:mipmaps=0 original.bc3.dds
```

Choose a compatible already-block-aligned source. Keep the original PNG.
The browser albedo DDS sidecars used in Songloom/Szion have full mip chains
and flipped UV orientation; do **not** use those files directly here.
This conservative native profile avoids a libobs OpenGL compressed mip
size calculation that can undercount the smallest block levels.

A 4096-square base image uses 8 MiB of BC1 or 16 MiB of BC3 payload vs 64 MiB RGBA8.
This is a format calculation, not driver VRAM, actual upload timing or
frame-rate measurement. No Spark proprietary shaders are used.

## Verification

- `scripts/verify-image-channel-runtime.sh`: actual OBS 32/33 worker,
  `GS_DXT1` and `GS_DXT5` formats, asymmetric RGB and partial alpha sampled pixels, truncated and mismatched-format
  replacement retention, existing PNG/GIF paths.
- `scripts/verify-bc1-channel.sh /path/to/hypershader.so`: actual registered
  shader source, compiled effect, rendered colors, invalid replacement,
  clear, restore. Uses isolated Xvfb/Mesa by default;
  `HS_GPU_TEST=1` uses the current display and reports the adapter.
- Full module build and existing disabled-FastNoise image-switch regression,
  settings, dock, and builder checks passed locally. Windows/D3D and macOS
  remain unqualified. No installed plugin changed by these tests.

## Decoder retirement diagnostic

A direct CPU-only PNG decode/free probe observes a null texture and no graphics context before retirement. Both local OBS 32 and 33 print the same debug warning: gs_texture_destroy called while not in a graphics context. The public legacy free implementation and the installed OBS 33 free function both call destroy for loaded images even with null texture. This is a null-pointer cleanup diagnostic, not evidence of an allocated GPU texture being destroyed on the worker. Do not acquire graphics on the decoding lane merely to suppress it; the worker can be joined during teardown.

The local Texture Workbench **Compress** tab and `tools/block_texture.py`
produce this exact native single-level profile, with independent Pillow
decode error measurements. See [Workbench documentation](../tools/TEXTURE_WORKBENCH.md).
The source probe also accepts `HS_ENCODE_FIXTURES=1` to validate actual
encoder-generated files instead of the hand-authored DDS fixture.

## Shared residency and pressure behavior

The explicit BC1/BC3 channels share an immutable native texture across
shader source/filter instances on the same OBS graphics device when the
format, dimensions, and complete block contents match. File name and
timestamp are not identity: loading a changed file produces a distinct
candidate. Hashing and exact byte comparison run only on the CPU asset
workers. The graphics lane looks up a canonical content identity, acquires
a lease, and creates a texture only on a miss. GIFs, ordinary images,
procedural data, live video, and mutable render targets are not shared
by this path. A source's sampling settings and playback state remain local.

The default module-wide compressed payload budget is 128 MiB and at most
256 live allocations. The CPU-side content index has 512 weak entries;
live compressed payloads also retain one CPU copy per unique asset for
exact equality checks. These limits do not account for transient decoder
buffers, pending requests, driver overhead, or unrelated GPU allocations.
No unbounded idle cache: the final lease destroys the texture and returns
its payload charge immediately. Replacement admission includes the old
visible allocation until the candidate succeeds; a hit can be acquired
even when the budget is full. A miss without room is rejected with an OBS
log warning, retaining the previous valid image. Free unused channels,
then clear/reselect the desired file to retry. No forced eviction, no
automatic lossy recompression, and no render-thread file IO or hashing.
The registry is serialized by the single OBS graphics device's ownership
contract; it does not share textures across devices or processes.

Worker regression uses an intentionally tiny 48-byte test-only budget:
identical BC1 under two filenames shares an actual libobs texture; a
different BC1 is denied when a 32-byte BC3 is live, preserves the visible
image, and succeeds after BC3 retirement. The registered-source test
also creates a second source, checks identical pixels and peer teardown,
and requires a real reuse event and final payload=0. Both Mesa and
RTX 2070 SUPER were qualified. Full 128 MiB saturation, actual driver
VRAM, cross-platform graphics backends, and frame-time benchmarks are
not measured by these tests.
