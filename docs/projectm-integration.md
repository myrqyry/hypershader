# Milkdrop preset playback in HyperShader

## Architecture decision

Use the existing **hypershader Source** experience, with an integrated
Milkdrop preset renderer and the ordinary audio source selector, instead
of creating a second OBS plug-in, capture window, or manually started
visualizer service. The existing custom shader compiler, feedback graph,
audio/beat uniforms and approved native preset library remain independent.

[projectM 4.1.8](https://github.com/projectM-visualizer/projectm/releases/tag/v4.1.8)
provides a reusable LGPL-2.1-or-later C API for local Milkdrop presets,
PCM ingest, analysis and OpenGL rendering. It is the implementation base.
At [MilkDrop3 revision 6b39088](https://github.com/milkdrop2077/MilkDrop3/tree/6b39088f789441e18cc1665519ee7ffe439cece5/code),
the Windows visualizer code has a BSD-3-Clause notice and its historical
native project uses Direct3D 9 and D3DX9. Its live preset blending,
mash-up, beat-triggered changes and browser interaction inform the UX,
not the renderer backend. Preset files, textures, fonts, bundled binaries
and other assets require separate provenance review; this work imports none.

### Rendering contract

The pinned library's `ProjectM::RenderFrame` explicitly binds draw
framebuffer zero for final output. Invoking it inside OBS's
`video_render` with the current OBS graphics context would violate
the compositor's graphics ownership. Its OpenGL API also cannot be
assumed to work against Windows OBS's D3D11 device.

Use one owned rendering context on a bounded worker, independently of
OBS's current graphics context. Production admission requires a bounded
PCM SPSC handoff (real selected source or mix, stereo samples with the
correct sample count and rate), a latest-frame mailbox with explicit
ownership, generation IDs for resized or replaced surfaces, and OBS
graphics-only texture creation/upload/draw. The OBS callback must never
wait on projectM, preset parsing, GPU fences or the worker. Show the last
valid frame while changing presets; malformed or absent presets report a
specific error without replacing it. Deactivate and destroy owned
resources safely when the source disconnects or closes.
The worker starts from the source lifecycle and requires no user setup
or separately started service.

The initial portable bridge is RGBA8 readback on the worker followed by
a dynamic OBS texture upload; the only initial verified alpha contract is
opaque. A shared texture route can replace CPU transfer when its specific
platform/API ownership and synchronization are tested. Do not describe a
GPU-only path, alpha compositing, HDR output or arbitrary preset support
as qualified without the corresponding evidence.

Expose local `.milk` import, a searchable collection, next/previous,
random and timed/beat-driven changes, fade duration, resolution and
update-rate cap, plus an ordinary OBS hotkey surface. Reuse HyperShader's
existing beat/bar telemetry for host selection policy instead of duplicating
a separate user-visible audio setup. The PCM input needed by projectM is
not the same as the existing eight-band or waveform texture.
MilkDrop3's `.milk2` double-preset format is **not** an established
projectM 4.1.8 contract; implement an explicit bounded two-engine scene
with a documented transition/preset pair format before claiming native
`.milk2` compatibility. Avoid silently importing unknown assets, running
untrusted code outside the preset evaluator, or claiming that presets
from the entire ecosystem are safe. Limit file sizes, external references,
textures, compile queues and resolution; retain a safe prior frame and
clear status if a preset fails.

## Developer proof

`scripts/verify-projectm-bridge.cpp` exercises the pinned library on a
separate EGL pbuffer/context and real libobs texture rendering. It feeds
numeric, non-musical PCM solely to the in-memory test engine, with no
sound playback, proves that a static visual responds to the signal
while the silent baseline is stable, switches between original inline
visual presets, observes missing-preset rejection and the retained
output, then draws the six frames through OBS's native base effect and
reads them back byte-for-byte. No projectM or MilkDrop source/assets are
vendored, installed, or distributed with this test; no production source
registration or existing OBS state is changed.

For a reproducible Linux test, download only the 4.1.8 source release
`libprojectM-4.1.8.tar.gz` from the link above and verify SHA-256
`f72135e8b8e5fd807f908537255b41ac7ba4830309265e830cb756535487239e`.
The release includes its source dependencies. Build into a dedicated
temporary prefix:

```sh
cmake -S libprojectM-4.1.8 -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DENABLE_SYSTEM_PROJECTM_EVAL=OFF \
  -DENABLE_INSTALL=ON -DENABLE_PLAYLIST=OFF -DBUILD_TESTING=OFF \
  -DCMAKE_INSTALL_PREFIX="$PWD/projectm-prefix"
cmake --build build -j2
cmake --install build
PROJECTM_PREFIX="$PWD/projectm-prefix" scripts/verify-projectm-bridge.sh 1920 1080
```

The test expects EGL/OpenGL development headers and the existing
libobs development installation. For software OpenGL, run the script
under `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a`.

### Measured local evidence

RTX 2070 SUPER, native libobs 32.0.1, projectM 4.1.8, original simple
preset/soft-cut pairs, 125+ synchronous render/readback samples and six
OBS upload/draw samples per size:

| Size | Stage render + readback p95 | OBS upload p95 | Exact OBS draws |
| --- | ---: | ---: | ---: |
| 640 × 360 | 1.830 ms | 0.054 ms | 6/6 |
| 1280 × 720 | 2.710 ms | 0.326 ms | 6/6 |
| 1920 × 1080 | 3.380 ms | 0.505 ms | 6/6 |
| 640 × 360 Mesa llvmpipe | 4.895 ms | 0.105 ms | 6/6 |

The initial original feedback-heavy fixture tested five direct
texture transfers per size. Its measured
1080p render/readback was 5.245 ms p95 and upload 0.466 ms p95;
it is supplementary performance evidence, not the repeatable proof.
The final static audio witness changed 74,661 of 2,073,600 pixels at
1080p versus 13 changed between silent frames and 1,246 after failed
preset selection. This is not a real-time scheduling guarantee, a whole
preset-collection benchmark, audio capture integration, or Windows/macOS
qualification. The actual source, packaged library/notice delivery,
arbitrary preset safety and multi-platform contexts are the next
implementation boundary.
