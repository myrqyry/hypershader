# Compact Shader Lab

The standalone hypershader Visual Builder now has a local text-based shader
lab for the external Twigl dialect. The native OBS module still renders
native .effect files; the browser is an authoring and capture surface, not
a replacement renderer or a dependency of the native filter.

## Open the lab

From the repository, serve its standalone tools on loopback:

```sh
python3 -m http.server 8080 --bind 127.0.0.1 --directory tools/shader-builder
```

Open http://127.0.0.1:8080/twigl.html or choose Compact Shader Lab from the
Visual Builder header. Use a WebGL2-capable browser. No account or service
is needed for local editing, compilation, captures or sound synthesis.

- Select Classic, Geek, Geeker or Geekest. Paste a source or open a GLSL file.
  GLSL ES 1.00/3.00 single-output conventions are normalized for WebGL2.
- Live compile debounces edits; invalid drafts retain the previous valid
  preview and disable export. Pause/reset controls stop or clear history.
- Import source-bearing Twigl links locally. Newer public snapshot links
  perform an explicit, bounded, read-only GET to Twigl's public database.
  No credentials, SDK, analytics, writes or automatic link execution.
  Review imported source and click Compile. Live broadcast links are rejected.
- Create a local share link with source (and optionally sound source) encoded
  in its URL fragment. It works at the same lab URL without an upload.
- Export or copy the native candidate, open or paste it in hypershader's
  native Shader Builder, and Validate Native Shader before Apply to the
  selected source. Prefer a hypershader Source for procedural imagery.
  These exports are not camera beauty filters or automatically safe overlays.
- Export PNG/JPEG, or record video-only WebM for up to 30 seconds
  (approximately 64 MiB cap, subject to the final recorder chunk).

## Sound shaders

A stereo `vec2 mainSound(float time)` is rendered into local GPU blocks,
decoded as 16-bit stereo PCM, and assembled at 48 kHz. Generate 1–10 seconds
with cancellation; audition at a reduced playback volume or export WAV.
While auditioning, the graphics sound input receives measured RMS level.
The manual sound slider is otherwise a test input. No generated sound is
played automatically when importing a link. WebM capture is video-only.
This is not a real-time native sound shader or HyperDSP integration.

## Native import CLI

```sh
node scripts/import-twigl.cjs --mode geekest input.glsl output.effect
node scripts/import-twigl.cjs --url 'https://twigl.app/?mode=3&source=...' --output output.effect
```

A public snapshot URL can also be passed explicitly. The CLI never overwrites
an existing file or modifies a scene. Export success does not imply native
compilation; use the native compiler and inspect visual output.

## Compatibility boundary

The browser has Twigl's original Geekest snippet library (see
[upstream notices](../tools/shader-builder/TWIGL-SNIPPETS-LICENSE.md)).
Native export uses a narrower explicitly supported subset: time, resolution,
frame index, pointer approximation, a single feedback texture, scalar
arithmetic helpers, HSV and simple hash noise. The native sound uniform is
an approximation using OBS audio level, not generated sound. Browser
feedback is RGBA8; native history follows OBS's own precision and timing.
Native conversion is not a general GLSL compiler. Matrix operations,
simplex noise, derivatives, advanced texture functions, multiple render
targets, unsupported uniforms and arbitrary directives are rejected or
require further porting. Browser compilation and native pixel tests are
separate acceptance boundaries. Direct native dock URL import, multi-target
preview/export, GIF capture, live remote collaboration, native/HyperDSP
sound synthesis, and cross-platform/HDR qualification remain outstanding.

Imported community shaders retain their individual authorship and licenses.
Public visibility or successful import does not establish redistribution
rights. The adapter includes only the reviewed MIT-licensed snippet library,
not a community shader collection.

## Verification

```sh
npm run verify:twigl
npm run verify:twigl:browser
npm run verify:twigl:obs -- /path/to/hypershader.so /path/to/data
```

The browser test needs Chromium/Chrome, Node 22+ and ffprobe. It checks
actual rendered pixels, four syntax modes, feedback, original snippets,
compile rollback, link/editor behavior, generated audio and decoded WebM
frames. The native probe uses isolated libobs/OpenGL contexts to compile
original fixtures and verify pixel orientation and history accumulation.
No live scene or user installation is modified. CI includes deterministic
adapter checks and native loader/readback qualification; browser/capture
qualification is currently a local check.
