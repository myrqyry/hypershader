# Procedural noise

Inspired by [FastNoise2](https://github.com/Auburn/FastNoise2)'s composable
noise fields. The native GPU implementation is independent of FastNoise2;
an optional CPU texture backend links FastNoise2 itself.

**Noise Atelier** is a source shader. Select a 4D fractal, ridged 4D
fractal, 2D cellular distance or 3D fractal field. Adjust scale, octaves
(1–5), seed offset, domain warp, Z/W slices and evolution speed. Use
grayscale for a field or the editable three-color palette for a material.
Set speed to zero for a reproducible still image. Cellular uses a fixed
3x3 feature neighborhood; Z/W can translate and warp that field, not
change its dimensionality. With warp off, 3D ignores W. With warp on,
the shared 4D warp can introduce W variation into the 3D field.

Shader authors can include ../../stdlib/procedural_noise.glsl directly:
hs_noise3, hs_noise4, hs_fractal3, hs_fractal4, hs_cellular2 and
hs_domain_warp4. These use quintic-smoothed lattice value noise,
bounded octaves, normalized amplitude and a bounded feature jitter.
The GPU field modes require no CPU buffer generation, image uploads, or
history.
The original noise.glsl and its 2D-slice fbm overload are deliberately
unchanged; existing effects retain their behavior.

Native pixel tests exercise dimensional independence, ridged/cellular
selection, domain warp, octave and seed changes, fixed-slice repeatability,
and mean absolute 8-bit red-channel change across a Z lattice boundary
(.999 to 1.001): 0.077 code values on the tested software GL backend.
This is not a physical GPU throughput measurement, strict cross-device
floating-point reproducibility guarantee or seamless tiling promise.

## Optional FastNoise2 texture inputs

Any shader with a texture input can select **Procedural Noise (FastNoise2)**
when the plugin was built with the optional backend. In Noise Atelier,
select Field → Texture Input, expand Baked Noise / Texture and select that
input type. Use either the grayscale or three-color palette; the GPU
field controls are not applied to the baked texture. Without an input the
field value is zero. Normal image/source textures can also supply the field.

Four fixed shallow graphs: Simplex FBm, Ridged Simplex, Cellular Distance,
Warped Simplex FBm. Resolution is a power of two from 64 to 1024, seed
±1,000,000, scale 1–32, octaves 1–5 (fractal modes); seamless tile uses
the library's 4D periodic grid generator rather than duplicating edges.
The domain warp uses fixed amplitude/scale for now. Arbitrary encoded
graphs are intentionally not accepted. The raw value is mapped from
[-1,1] into clamped opaque grayscale RGBA8. There is no per-frame CPU
noise generation.

Requests share the existing four-slot image worker. Identical settings
retain the GPU texture; changed settings replace the pending request;
superseded generations cannot publish. An invalid replacement retains
the current valid noise texture, and changing input type cancels and
retires its previous state. Clearing the input removes its texture.
One upload per source/frame, shared with regular images. The worker
allocates at most 4 MiB of float samples and 4 MiB of RGBA8 pixels for
one 1024² noise request; up to four results and four resident textures
can coexist. This is not a total-process memory or render-frame-time
guarantee. In-flight computation is not forcibly interrupted; the
worker joins at destruction. Failed GPU publication retains the old
texture.

A process-wide CPU cache shares immutable RGBA8 fields across source
workers using the complete six-setting recipe as the key. Concurrent
identical requests coalesce; independent recipes generate independently.
Successful results use a least-recently-used cache capped at 16 MiB and
32 entries. Eviction does not invalidate in-flight or ready assets, so
the cap covers cache residency only, not all outstanding shared owners,
transient float buffers, or GPU textures. No disk cache or cross-source
GPU ownership. Cache lookup, generation and coalescing occur solely on
asset workers, never in the graphics callback. The existing latest-wins
mailbox still controls publication, and each source uploads and retires
its own texture. A generation failure wakes waiters and permits retry.

The standalone `scripts/verify-noise-field-cache.sh` checks shared
ownership, concurrent coalescing, LRU/byte/entry limits, oversize and
failure recovery. The native texture probe checks two independent sources
rendering the same cached recipe and surviving peer retirement, with
one debug-recorded generation for the repeated recipe.

### Building

Default builds are unchanged: HYPERSHADER_FASTNOISE2 is OFF, no new
network fetch or dependency. Enable only with an explicitly provisioned
FastNoise2 1.1.1 CONFIG package. The tested Linux dependencies were
FastNoise2 commit 903c1f2d2f9d53ddce94cd223f32727d9ab3aeaa (v1.1.1)
and its FastSIMD pin 16450dae9528727e500e7254f635a671f9c7ee2d.
Both upstream MIT notices are packaged in data/licenses/.

Example (dependency setup is an explicit network operation):
```sh
git clone --depth 1 --branch v1.1.1 https://github.com/Auburn/FastNoise2.git /path/to/FastNoise2
test "$(git -C /path/to/FastNoise2 rev-parse HEAD)" = 903c1f2d2f9d53ddce94cd223f32727d9ab3aeaa
cmake -S /path/to/FastNoise2 -B /path/to/noise-build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF \
  -DFASTNOISE2_TOOLS=OFF -DFASTNOISE2_TESTS=OFF \
  -DFASTNOISE2_UTILITY=OFF -DFASTNOISE2_STRICT_FP=ON \
  -DCMAKE_INSTALL_PREFIX=/path/to/noise-sdk
cmake --build /path/to/noise-build -j 4
cmake --install /path/to/noise-build
# Add these options to the normal plugin CMake configuration:
# -DHYPERSHADER_FASTNOISE2=ON
# -DFastNoise2_DIR=/path/to/noise-sdk/lib/cmake/FastNoise2
```

Upstream's pinned release disables stack protection in its SIMD dispatch
target. For Linux, prefer `scripts/provision-fastnoise2-linux.sh` with
local Git checkouts at the two revisions above and a new output directory.
It archives exactly the pinned source (no changes to the checkouts),
restores strong stack protection, uses the local FastSIMD source with
fetching disabled, audits compile commands and checks for the stack
canary symbol in the static library. Example:

```sh
scripts/provision-fastnoise2-linux.sh /path/to/FastNoise2 /path/to/FastSIMD /path/to/new-noise-build
# Set FastNoise2_DIR to /path/to/new-noise-build/install/lib/cmake/FastNoise2
```

Linux qualification: seven dispatch compile entries have the strong
stack-protector flag; rebuilt hypershader passes the real Noise Atelier
texture-channel/image-switch probe and all 45 shipped shader cases.
Colorway's three offline procedural SVG recipes generate byte-identical
output with the hardened and original strict-FP libraries on this host.
This is a scoped build hardening, not a full security audit, stack
coverage of every function or cross-architecture reproducibility proof.
MSVC/ClangCL and macOS builds remain to be qualified.

### Qualification and remaining scope

`scripts/verify-fastnoise-channel.sh <module> data enabled` exercises
the native named texture slot; `atelier` exercises the shipped Noise
Atelier source, and `disabled` verifies the default optional-off module.
Tests include real rendered fields, deterministic seed repeat, all four
graphs, changes to tile and octave controls, rapid supersession with no
intermediate stale pixels, invalid-input retention, clear, image/CPU
noise type switches and property visibility. Isolated software OpenGL
only. No physical GPU upload/frame-time benchmark, Windows/macOS
qualification, arbitrary graph import, GPU graph compiler, or
sibling-project integration yet. Final enabled-module shipped catalog
45/45; image/GIF worker regressions on OBS 32 and OBS 33; settings,
dock, image ABI and release inventory checks passed. Default-off module
was independently built and its image/noise fallback probe passed.
