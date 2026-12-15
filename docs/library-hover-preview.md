# Native shader library hover preview

2026-12-07: reuse the existing private NativeGraphPreview display rather
than introduce a browser renderer or write temporary copies of installed
shaders. A 650 ms dwell starts one native effect with its original
relative include path and default parameter values. Source effects render
directly; filter effects run on a private neutral-gray Color Source.
No selected scene, target settings, audio input or tracking data are
used. The library-only internal setting suppresses both native MediaPipe
initialization and Sight subscriptions. No managed draft is created.

Category and External Plugins filters are independent; both retire the
active preview on catalog filtering. See [shader navigation](SHADER-NAMING.md).
A fixed-height region replaces the still with native output while it
is visible; the still returns when the preview stops. Scroll/leave,
catalog refresh/filtering, view change and tab/dock hide retire it.
Six seconds from submission (including compile time) limits the work.
At the cutoff the status explains the limit and invites re-hover to replay.
The Qt-thread pressure check reads the byte-identical Synapse
render_pressure_v1.hpp at admission and every 250 ms during the
preview. At >=90% of the configured frame budget, it defers or retires
the preview. No hard frame-time guarantee or GPU preemption.
One preview per library dock; not an animated thumbnail for every item.
Transitions, quarantined/managed revisions, non-native GLSL and paths
outside the installed root are excluded. Includes retain the normal
native loader's security rules. Unsupported platforms use still images.

## Evidence

2026-12-11 follow-up: the native X11 hover regression passed all seven
checks after the cutoff-message change. Measured hover-to-retirement
intervals were 6.435 and 6.952 seconds, including the 650 ms dwell.
The test confirms actual pixels, replay, cleanup and live-target isolation;
not physical GPU throughput or unsupported-platform rendering.


- Red catalog test failed before shaderLibraryPreviewPath existed.
  Green test passed path/type exclusions and existing catalog checks.
  The current curated repository intentionally excludes Rikiya; the
  historical 56-file assertion is conditional on that local collection
  being present (synthetic nested collection assertions remain).
- Native module rebuilt with Qt/Graph enabled. Actual isolated OBS/X11
  using software GL: Paper Tide (with its installed relative include)
  and Boiling Ink produced real window pixels. Seven checks passed:
  ready, source pixels, tab retirement, bounded timeout, unchanged
  live target, filter pixels and pointer-exit retirement. Logs explicitly
  show native model startup and tracking disabled for library sources.
- Existing actual Graph/Particle frontend regression: 34/34 checks
  passed, including animation, draft cleanup, cancellation, applied
  pixels and sprite preview. Native preview implementation is shared.
- Pressure guard uses the previously qualified shared timing reader;
  the hover test did not independently inject high render pressure.
  OBS reported two outstanding allocations at shutdown in the
  isolated library probe; their origin was not investigated.
  No physical GPU render throughput claim, Windows or Wayland
  qualification, complete shader-library render audit or installation.
  Filter effects requiring spatial/depth/audio inputs cannot represent
  those inputs accurately on the gray sample.

Reproduce:
```sh
scripts/verify-shader-library-browse.sh
scripts/verify-library-hover-obs.sh /path/to/hypershader.so
scripts/verify-graph-dock-obs.sh /path/to/hypershader.so
```

Local evidence: /tmp/hs-library-hover.xHIJk1/obs.log and
/tmp/hs-graph-dock-probe.bx8maH/obs.log. No production OBS profile changes.
