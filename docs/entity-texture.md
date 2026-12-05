# Native entity texture reuse

The EnTT scene producer supplies a fixed 100-record RGBA32F texture
(`entityTexture`, 100×1). Each record contains normalized x, y, scale and
type; unused slots retain the serializer's (-1, -1, 0, 0) sentinel.
The shader also receives `entityCount`. The legacy uniform-array path
remains unchanged.

An independently implemented, per-instance cache retains the exact
last successfully transferred row (1,600 bytes). Identical rows skip
the texture map/copy/unmap. A changed row, including removed/hidden
records, updates the same texture. No floating-point tolerance,
hash-based equality, timing changes or alternate graphics backend.
The texture is still bound to the current effect on every applicable
render, including after shader replacement. A failed allocation or map
does not become a cache hit; the current render advertises zero entities
with the existing dummy texture, and later updates retry. Destruction
releases the texture within the OBS graphics context.

## Verification (2026-12-03)

- `bash scripts/verify-entity-texture-obs.sh`: real libobs/software
  OpenGL, byte-exact RGBA32F readback. One initial upload, 120 unchanged
  updates without another upload, movement/addition/removal each
  transferred; repeated empty row, independent caches, destroy/recreate.
- Fresh Linux headless Release module build with existing OBS SDK,
  frontend/Qt and inference disabled.
- `bash scripts/verify-entity-source-obs.sh /path/to/hypershader.so`:
  loads that actual module into isolated libobs, compiles two temporary
  native effects, verifies entity count 11, hidden-slot sentinel,
  evolving real EnTT physics and correct rebinding after shader reload.

No physical GPU timing, forced driver-map failure, live OBS GUI,
Windows/macOS, or inference-enabled build qualification is claimed.
Moving entities generally still need an upload each update; the
optimization targets unchanged snapshots/repeated renders.
