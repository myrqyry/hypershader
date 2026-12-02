# Spatial Studio

Add a hypershader video filter to a source, choose **Spatial Studio**, and the
filtered image becomes a double-sided, aspect-matched panel inside a procedural
8 × 5 × 10 unit room. No extra source, texture file, or AI model is required.

## Controls and inputs

- **Camera:** Free mode offers independent position, yaw, pitch, roll and
  vertical field of view. Orbit mode uses the same angles to look at the primary
  panel center; orbit distance is shortened when necessary to keep the camera
  inside the room. Free-mode position remains saved when switching modes.
- **Panel:** independent position and orientation, height, corner rounding and
  opacity. Curved display arc 0 is flat; 1–150 degrees wraps a cylindrical
  display toward its local positive normal while preserving the center and arc
  length. UVs follow arc length rather than projecting onto a flat plane.
- **Second Panel:** optional, independently transformed and curved live or
  image source connected to Texture Input 1. Its aspect follows its own
  texture. Enable explicitly; disconnecting or disabling it removes it.
  Input alpha can be interpreted as premultiplied (default for captured OBS
  sources) or straight, according to the input's actual representation.
  Each ray sorts the two panel intersections by distance before compositing
  back-to-front. Intersecting panels can therefore exchange foreground order
  across the same frame. At equal distances the primary panel wins.
- **Environment:** procedural room with grid, smooth corner shading and optional
  planar floor reflection of both panels. Alternatively connect a 2:1
  equirectangular panorama or a 3×2 cubemap atlas to Texture Input 0 and select
  the corresponding mode. If the channel is absent, the procedural room
  remains visible. Environment rotation is independent of camera rotation.
  Translation affects the panels but not an infinitely distant environment.
- **Output:** Mix 0 bypasses exactly. At full mix the environment is intentionally
  opaque, including behind transparent panel pixels.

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
analytic bounce of the two panels, not general ray-traced lighting.
Camera and panel trigonometry and lens setup run in the vertex stage; the
pixel stage performs ray intersections, sampling and compositing. Curved
panels retain the nearest valid intersection per panel, not two independently
composited surfaces. Edge coverage uses a bounded approximation of the
projected pixel footprint, not multisampling.

Independently authored native effect inspired by the supplied skybox audit;
no original shader source or assets were copied. SDR behavior is the
qualification target. Remaining expansion: Sight depth reprojection and
relighting, audio/Timeline camera automation, contact shadows, transparent
environments, additional layers and HDR.

## Verification

```sh
scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.spatial_studio.effect
```

The real native filter fixture checks exact zero-mix bypass, panel opacity
and transparent/partial/opaque source pixels, independent camera translation
and yaw, live panorama and six-face atlas sampling, disconnect fallback,
floor reflection response, second-panel front/back and crossing-plane
ordering, second-input alpha interpretation, centered orbit and curved
display response. The isolated Linux software OpenGL test does not qualify
physical GPU frame time, Windows/macOS, HDR or interactive OBS GUI.
