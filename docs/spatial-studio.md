# Spatial Studio

Add a hypershader video filter to a source, choose **Spatial Studio**, and the
filtered image becomes a double-sided, aspect-matched panel inside a procedural
8 × 5 × 10 unit room. No extra source, texture file, or AI model is required.

## Controls and inputs

- **Camera:** Free mode offers independent position, yaw, pitch, roll and
  vertical field of view. Orbit mode uses the same angles to look at the primary
  panel center; orbit distance is shortened when necessary to keep the camera
  inside the room. Free-mode position remains saved when switching modes.
- **Camera Path:** enable an optional A/B offset path on the current
  camera pose. Manual progress is seekable and can be animated as a shader
  property; select Linear or Smooth easing. End offsets control XYZ,
  yaw/pitch/roll, FOV, and orbit radius. Free mode uses XYZ offsets; Orbit
  mode uses the radius offset and retains the primary panel as its target.
  Pitch, position, FOV and orbit radius remain bounded. Yaw and roll
  offsets intentionally allow full turns rather than shortest-angle interpolation.
  Time ping-pong uses the host shader clock (one configured duration per
  leg); Musical bar ping-pong uses the existing four-beat bar phase, with
  each leg lasting two beats. Cycle phase offset applies to those automatic
  modes only. No additional clock worker is needed. With no confident
  musical signal, the manual progress is the fallback. To follow Timeline,
  enable **Follow Timeline musical clock**; pause and seek follow the
  producer, and stale provider data falls back to local audio or manual
  progress. This is a two-pose path, not a multi-keyframe spline editor.
- **Panel:** independent position and orientation, height, corner rounding and
  opacity. Curved display arc 0 is flat; 1–150 degrees wraps a cylindrical
  display toward its local positive normal while preserving the center and arc
  length. UVs follow arc length rather than projecting onto a flat plane.
- **Second, Third and Fourth Panels:** optional, independently transformed
  and curved live or image sources connected to Texture Inputs 1, 2 and 3
  respectively. Each aspect follows its own texture. Enable each explicitly;
  disconnecting or disabling a channel removes that panel.
  Input alpha can be interpreted as premultiplied (default for captured OBS
  sources) or straight, according to the input's actual representation.
  Each ray sorts up to four panel intersections by distance before compositing
  back-to-front. Intersecting panels can exchange foreground order across
  the same frame. At equal distances, the primary wins, followed by inputs
  1, 2 and 3. The existing two-panel fast path remains when no extra panels
  contribute. Shadow rays combine opacity without sorting.
- **Environment:** procedural room with grid, smooth corner shading and optional
  planar floor reflection of all enabled panels. Alternatively connect a 2:1
  equirectangular panorama or a 3×2 cubemap atlas to Texture Input 0 and select
  the corresponding mode. If the channel is absent, the procedural room
  remains visible. Environment rotation is independent of camera rotation.
  Translation affects the panels but not an infinitely distant environment.
- **Output:** Mix 0 bypasses exactly. At full mix the environment is intentionally
  opaque by default, including behind transparent panel pixels. In panorama
  and cubemap modes, enable **Preserve environment alpha** for transparent
  windows or cutouts that reveal OBS sources underneath. Match the input
  alpha mode to the actual source (premultiplied or straight).
- **Lighting:** environment color spill uses three directional samples from
  the connected environment (or the procedural room color). This is an
  inexpensive artistic tint, not physically integrated irradiance. The
  directional light controls also drive optional five-ray feathered panel
  shadows on room surfaces; all enabled panels' coverage and opacity affect them.
- **Sight:** when the upstream Sight depth filter is available, the primary
  flat panel can use edge-aware relative-depth normals for lighting and
  bounded UV parallax. Missing depth restores the ordinary panel. No
  depth model is bundled or separately invoked. The additional and curved
  panels do not use the primary source's depth map.
- **Motion:** Audio FOV punch responds to the existing audio envelope/beat;
  Beat phase yaw sway follows the existing beat phase and confidence. Both
  are off by default. The existing **Follow Timeline musical clock** option
  can provide the phase when Timeline is installed and fresh; ordinary
  audio still uses the selected OBS audio source. See [audio visualizer
  clock contract](audio-visualizer.md#optional-timeline-clock).

### 3×2 cubemap atlas layout

Use six square faces in this order, with each face oriented to the local
right/up directions:

| Front (-Z) | Right (+X) | Back (+Z) |
| --- | --- | --- |
| Left (-X) | Top (+Y) | Bottom (-Y) |

The face lookup insets by half a texel to avoid bilinear reads from adjacent
cells. It does not repair mismatched face content, orientation or mipmaps.

## Rendering contract

Coordinates: right-handed, +X right, +Y up, -Z forward; camera remains inside
the room. Positive pitch looks upward; rotations apply roll, pitch, yaw.
Panel UVs remain oriented top-to-bottom. The room blocks panel pixels behind
walls; infinite environments have no finite walls. The reflection is one
analytic bounce of the enabled panels, not general ray-traced lighting.
Camera and panel trigonometry and lens setup run in the vertex stage; the
pixel stage performs ray intersections, sampling and compositing. Curved
panels retain the nearest valid intersection per panel, not two independently
composited surfaces. Edge coverage uses a bounded approximation of the
projected pixel footprint, not multisampling. Compositing now uses
premultiplied intermediates for depth-sorted source-over and returns straight
RGB/alpha to the filter host. The existing source-alpha convention is
unchanged. Depth parallax is an approximate visible height-field warp, limited
to ±0.08 UV per axis with four discontinuity checks and alpha-surface
protection. It does not reconstruct hidden surfaces, change silhouette/depth
ordering, or provide metric 3D geometry. Lighting is SDR artistic shading;
not HDR/PBR radiometry.

Independently authored native effect inspired by the supplied skybox audit;
no original shader source or assets were copied. SDR behavior is the
qualification target. Remaining expansion: richer spatial A/B modes,
multi-keyframe camera paths, physical GPU budgets,
cross-platform and HDR qualification.

## Verification

```sh
scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.spatial_studio.effect
```

The real native filter fixture checks exact zero-mix bypass, panel opacity
and transparent/partial/opaque source pixels, independent camera translation
and yaw, live panorama and six-face atlas sampling, disconnect fallback,
floor reflection response, second-panel front/back and crossing-plane
ordering, second-input alpha interpretation, all 24 four-panel depth permutations,
equal-depth ties, fourth-input loss and fourth-panel shadows/reflections,
centered orbit and curved
display response. It additionally checks shadows, environment tint,
transparent environment alpha, missing Sight depth and a real PCM-driven
FOV change. For controlled depth and beat-phase GPU checks:

```sh
scripts/verify-spatial-sight.sh
```

A separate opt-in local model integration probe reuses the existing Sight
model harness (no network downloads):

```sh
scripts/verify-sight-relight-model.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL /absolute/path/to/filter.spatial_studio.effect
```

Supply the module's normal runtime library search path if its ONNX runtime
is not discoverable. This path exercises actual relative-depth inference,
borrowed GPU texture consumption, lighting, parallax, disable/recover and
zero mix on a synthetic video source. It is not a live camera or normal GUI
test. The controlled fixture verifies path endpoints, easing, time and bar
ping-pong, phase offset, orbit radius/FOV and missing-clock fallback.
The real Timeline GUI probe additionally tests Spatial Studio bar endpoints,
paused position, wrap, stale clock fallback and recovery with the installed
Timeline and HyperShaderFX modules (isolated OBS configuration). The isolated Linux software OpenGL render
tests do not qualify physical GPU frame time, Windows/macOS, HDR or
interactive OBS GUI.

## Spatial Gallery transition

In Scene Transitions, add a hypershader Transition and choose Vfx Lab >
**VFX: Spatial Gallery**. It consumes the actual outgoing and incoming
scene textures without requiring a Spatial Studio filter. The camera retreats
and travels between two side-by-side displays, then returns to the incoming
scene at full size. Control the retreat, spacing, panel tilt, strength, timing
bias, gallery brightness, grid and floor reflection. The endpoint scenes
are returned directly; near-endpoint edge coverage is tapered to avoid an
opacity flash. The intermediate gallery intentionally becomes opaque. The
stateless effect depends only on transition progress, so seeking does not
accumulate render history. This is a two-panel spatial transition, not
a dual-scene Sight reconstruction or a full virtual camera path editor.

See [VFX Lab](VFX-LAB.md) for the native test harness. Partially transparent
scene inputs, physical GPU performance, HDR and non-Linux backends remain
unqualified.
