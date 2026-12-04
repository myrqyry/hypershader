# Optional native compressed image channels

In a shader's existing image-channel file picker, choose **BC1 compressed
texture** and a local `.bc1.dds` file. This is an explicit format selection,
not automatic compression of PNGs, GIFs, OBS sources, procedural data, or
other DDS files. Other file names continue through the existing OBS decoder.

The native worker reads the bounded legacy DDS header and BC1 (DXT1)
blocks off the graphics thread. The existing latest-wins upload path
creates a static `GS_DXT1` texture using public libobs APIs. No intermediate
RGBA decode, runtime GPU encoder, readback, or new dependency. Invalid
files and failed GPU allocation retain the prior valid channel; clearing
or switching channel type releases it as before.

Supported profile: two-dimensional single-level DXT1, both dimensions
multiples of four from 4 to 8192, at most 16,777,216 pixels, exact base
payload size, no DX10 header, cube maps, volumes, or mip chains. Use
ordinary top-to-bottom image orientation for OBS. DXT1 may have
one-bit transparency; it is not suitable for general alpha gradients,
exact data/ID buffers or HDR. The existing shader sampling convention
is unchanged (not a separate sRGB conversion path). For example, using
an existing local ImageMagick installation:

```sh
convert original.png -define dds:compression=dxt1 -define dds:mipmaps=0 original.bc1.dds
```

Choose a compatible already-block-aligned source. Keep the original PNG.
The browser albedo DDS sidecars used in Songloom/Szion have full mip chains
and flipped UV orientation; do **not** use those files directly here.
This conservative native profile avoids a libobs OpenGL compressed mip
size calculation that can undercount the smallest block levels.

A 4096-square base image uses 8 MiB of BC1 payload vs 64 MiB RGBA8.
This is a format calculation, not driver VRAM, actual upload timing or
frame-rate measurement. No Spark proprietary shaders are used.

## Verification

- `scripts/verify-image-channel-runtime.sh`: actual OBS 32/33 worker,
  `GS_DXT1` format, asymmetrical red/green sampled pixels, truncated
  replacement retention, existing PNG/GIF paths.
- `scripts/verify-bc1-channel.sh /path/to/hypershader.so`: actual registered
  shader source, compiled effect, rendered colors, invalid replacement,
  clear, restore. Uses isolated Xvfb/Mesa by default;
  `HS_GPU_TEST=1` uses the current display and reports the adapter.
- Full module build and existing disabled-FastNoise image-switch regression,
  settings, dock, and builder checks passed locally. Windows/D3D and macOS
  remain unqualified. No installed plugin changed by these tests.
