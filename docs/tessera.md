# Tessera — Spatial Instruments

Original native hypershader effects inspired by spatial conditioning and
motion-aware shading, without a diffusion model or an external render daemon.
The collection is installed with the regular shader assets. It consumes
compatible Live Latent Lab Sight publications; hypershader does not run depth
inference itself.

## Start with depth

Add **lll.sight Depth Camera** upstream of hypershader on the same video source.
Select a compatible model, and use its original-video output rather than a
visible depth-map preview. In hypershader select **Tessera** in Category, choose
an effect, enable **Use Sight shared snapshots**, and choose the appropriate
channel. Check depth freshness and set Effect Mix conservatively.

| Effect | Main controls | Behavior |
|---|---|---|
| Depth Dolly | Dolly, Anchor Depth, Depth Boundary Tolerance | Signed depth-weighted radial zoom about frame center. |
| Parallax Orbit | Orbit Amount, Arc Angle, Anchor Depth | Signed lateral displacement, weighted by inverse depth and aspect ratio. |
| Spatial Puppet | Offset, Rotation, Scale, Pivot | Inverse transform inside the subject matte. Requires both depth and matte. |
| Chromatic Geometry | Effect Mix | Red = screen X, green = screen Y, blue = normalized relative inverse depth. |
| Depth Fracture | Fragment Size, Scatter, Pattern Seed | Deterministic cell displacements with depth-aware boundary protection. |
| Depth Stipple | Dot Spacing, Point Size | Grid-sampled video colors; closer depth increases apparent dot size. |
| Spatial Dissolve | Fragment Size, Dissolve Progress, Pattern Seed | Depth-weighted cells fade to transparent; place a second scene/source underneath. |
| Tracking Ink | Ink Density, Tracking Strength, Memory Half-Life | Motion/edge-sensitive ink with fading advected coverage. |
| Surface Memory | Tracking Strength, Memory Half-Life | Decaying temporal color blend, following measured motion. |
| Geometry Trails | Tracking Strength, Memory Half-Life | Bright color history with decay and depth rejection. |
| Point Cloud | Point Spacing, Point Radius, Camera X/Y | Projects observed colored points through a translated virtual pinhole camera; nearer samples win overlaps. |
| Subject Choreography | Offset, Rotation, Scale, Pivot | Moves the complete subject matte and its source pixels as a transparent layer. |
| Perspective Morph | Start/End X/Y, Camera Progress, Smooth Camera Path | Interpolates bounded virtual translations on one depth-bearing image with boundary rejection. |
| Temporal Sculpture | Capture Spacing, Layer Separation, Older Layer Opacity, Camera X/Y, Clear History | Projects two time-separated color/depth captures with distinct depth and lateral offsets. |

Spatial Puppet also needs a compatible Subject Cutout matte. The mask is a
constraint, not an isolated object mesh; the effect moves interior texture and
does not reconstruct newly exposed background or shift the entire silhouette.

Use **Subject Choreography** to move the actual silhouette instead. It requires
depth and matte publications and transforms the matte and its donor color
together. At Effect Mix 1 the background is transparent. Put an independently
captured background or clean plate underneath; it does not fill occluded
background pixels. At intermediate mix it blends the original with the cutout.


## History instruments

For Tracking Ink, Surface Memory and Geometry Trails, also add Sight Spatial
Motion upstream, and enable the appropriate shared-snapshot route. Use a
compatible producer on the same source. These filters allocate two full-size
persistent graph buffers plus their previous-frame counterparts. One contains
depth and validity, the other contains ink or color history. The first frame
starts a new history; subsequent renders only apply displacement when a new
flow sequence is present. History fades by seconds, and current/previous depth,
path discontinuities, flow coverage, low confidence and contradictory certified
content reject unsafe reuse. The three effects return the original frame when
required signals are missing. Enable Clear History, then disable it to start
fresh; Effect Mix zero also clears history.

## Point projection and temporal sculpture

Point Cloud samples on a regular pixel grid, maps normalized inverse depth to
a bounded positive depth range, and forward-projects points under lateral camera
translation. A bounded 5×5 candidate neighborhood resolves nearest depth and
antialiased coverage. Camera controls are in point-spacing cells, not meters.
Unlike Depth Stipple, the individual projected centers actually move with depth.

Temporal Sculpture stores a small uniform clock and two quarter-resolution
(color + encoded inverse depth) persistent history targets with previous-frame
counterparts. At each capture interval the latest capture becomes the older
layer; between captures they remain fixed. Point projection and nearest-depth
selection operate across both layers. The older layer is shifted deeper and
laterally; its opacity controls the visible older splat coverage. The history
contains observed opaque samples, not inferred hidden surfaces; transparent
input pixels are not captured into those depth/color layers. Clear History,
Effect Mix zero or missing depth invalidate the capture history. Camera
Progress in Perspective Morph can be animated with the existing modulation
system; the effect interpolates views of one input, not separate OBS scenes.

## Practical limits

- Relative inverse depth is not a calibrated metric camera pose. Dolly, orbit,
  fracture, morph and puppet are bounded screen-space warps. Point Cloud and
  Temporal Sculpture perform bounded projection of observed relative-depth
  points; they cannot see behind objects or provide unrestricted 3D navigation.
  Depth Stipple remains a point-cloud look without viewpoint projection.
- Warp effects reject depth boundaries and alpha mismatches conservatively.
  Spatial Dissolve, Point Cloud, Subject Choreography and Temporal Sculpture
  intentionally vary alpha. Associated RGB is used internally and converted
  to straight RGB for native Draw so soft coverage is applied only once.
  The other filters preserve source alpha. SDR is the qualified path.
- Motion history is creative temporal feedback, not a verified long-term
  3D surface tracker. Missing or stale signals fail dry, not through invented
  geometry. Subject Choreography moves a 2D cutout, not an independently
  tracked 3D object; Temporal Sculpture keeps two observed layers, not a
  persistent fused world model.
- Effects have bounded per-pixel sampling; the history filters need additional
  memory and GPU passes. No frame-rate guarantee, live production acceptance,
  HDR, Windows or macOS runtime certification is implied.

## Development

Generated standalone effects are in `data/shaders/root/tessera`.
Edit `scripts/generate-tessera.py`, regenerate and run
`python3 scripts/generate-tessera.py --check`.
`scripts/verify-tessera.sh` draws actual libobs techniques with controlled
depth, matte, alpha and flow textures. It verifies dry fallback, effect
response, boundary protection, depth rejection, clear/first-frame behavior,
content conflict, low coverage and one-step motion versus repeated rendering.
The native shipped-catalog audit checks all fourteen real preset-loader contracts.
Release staging pins the exact generated assets.

## Local verification record (2026-12-12)

All fourteen compiled and drew actual pixels with controlled textures on Mesa
and the NVIDIA RTX 2070 SUPER. The point occlusion oracle selected the nearer
point (red 127 versus far red 103 after removing the nearer sample). The
sculpture clock/rotation oracle checked capture cadence and previous-layer
rotation. The shipped-catalog audit passed all 91 effects with the existing
Linux OBS module and current data; the focused native Tessera property-picker
found all fourteen presets and resolved the selected path. The legacy full
picker test expects upstream Shabon/Rikiya collections absent in this curated
asset tree; its existing assertions remain unchanged.

An opt-in real Sight/hypershader integration test is available:

```sh
scripts/verify-tessera-live.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL [CUTOUT_MODEL]
```

Set `HS_TESSERA_CURRENT_DISPLAY=1` for either native probe to use the existing
X11 display and hardware OpenGL instead of isolated software OpenGL.
Using local Depth Anything V2 Small ONNX, U2Net ONNX (CPU cutout) and the
Sight Spatial Motion producer, all fourteen effects produced their intended
rendered changes and dry fallback. The native test checks actual silhouette
translation and alpha edges, coexisting distinct warm/cool sculpture captures
and clear, and all fourteen translucent dry paths. Both Mesa and NVIDIA native
OBS integrations passed. These tests used an isolated 320×192 video fixture;
they are not a full new binary build, streaming FPS benchmark, production
installation, HDR or cross-platform qualification.
