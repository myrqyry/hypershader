# Milkdrop preset playback in HyperShader

## Source mode

On Linux with an X11/XWayland OpenGL display, add the ordinary
**hypershader Source** and select **Renderer → Milkdrop / projectM**.
Choose Aurora Orbit, Ember Lines, Violet Drift, or **Custom .milk file**.
Enable Sound uses the existing named OBS source; None listens to the
selected OBS mix. Turn audio off for a silent visualizer. Set source
dimensions, render FPS (15–60), Hold / Timed / Beat-timed cycling,
preset dwell and fade. Cycling applies to the three built-in presets;
a single custom file remains selected and has a Reload preset button.
Switching back to Native Shader preserves the shader path and controls.

The Linux build includes the pinned library automatically; no app,
daemon, separate plugin, user-installed projectM library or network
connection is needed at runtime. The independent context belongs to an
asynchronous worker that pauses and retires graphics when hidden.
The internal render is bounded to 1920 × 1080, scaled to the requested
source dimensions. Output is opaque SDR. The status procedure
`hypershader_milkdrop_status_v1` reports availability, selected mode,
active preset, render/upload counters, captured and nonzero PCM frames
and errors. Invalid preset selections retain the preceding valid preset;
the renderer logs a specific error, visible in a reopened Properties
dialog. No upstream preset pack or embedded artwork is included.

Custom import is limited to trusted local, texture-free regular
`.milk` files up to 256 KiB. Procedural noise and feedback textures work;
external image dependencies and `.milk2` files are outside this contract.
The build applies the explicit texture-boundary patch to exclude SOIL2,
its Apache ETC1/PVRTC components and embedded artwork; external texture
requests fail rather than silently reading files. The pinned source
and patch are part of the corresponding-source record. Windows and
macOS retain Native Shader; Milkdrop is not yet qualified there.
Do not treat local qualification as a public binary-release rights
clearance or arbitrary untrusted preset sandbox.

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
OBS's current graphics context. The implementation uses a bounded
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
reads them back byte-for-byte. The standalone proof does not install a module or modify OBS. The integrated Linux source below uses the same renderer boundary.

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
qualification. The separate proof does not qualify arbitrary preset safety or multi-platform contexts. The integrated Linux source has its own runtime qualification below.


## Integrated runtime qualification

`scripts/verify-milkdrop-source.sh` loads the built module in an isolated
libobs session. It drives the normal source selector with bounded numeric
PCM, checks real RGBA output, verifies mute (accepted samples, zero
nonzero samples), rejects a missing preset and an external shape texture,
cycles built-in presets, changes to the OBS mix, switches back to Native
Shader without losing its saved path, hides/shows and destroys the active
source before the capture input. NVIDIA and Mesa both pass.

```sh
HYPERSHADER_MODULE=/path/to/hypershader.so \
HYPERSHADER_DATA=/path/to/data scripts/verify-milkdrop-source.sh
```

Remaining work: collection folder browsing and manual next/previous,
verified beat-onset-specific cuts, dual-presets and `.milk2` import,
safe local texture support, independently qualified Windows/macOS
context backends and publication review. This mode does not claim those
capabilities.
