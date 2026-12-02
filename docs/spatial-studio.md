# Spatial Studio

Add a hypershader video filter to a source, choose **Spatial Studio**, and the
filtered image becomes a double-sided, aspect-matched panel inside a procedural
8 × 5 × 10 unit room. No extra source, texture file, or AI model is required.

- **Camera:** independent position, yaw, pitch, roll and vertical field of view.
- **Panel:** independent position and orientation, height, corner rounding and opacity.
- **Environment:** procedural room with grid and smooth corner shading; optional
  planar floor reflection of the panel. Select 360 panorama and connect a
  2:1 equirectangular image or live OBS source to Texture Input 0. If the
  channel is absent, the procedural room remains visible. Panorama rotation
  is independent of the camera; translation changes the panel but not the
  infinitely distant panorama.
- **Output:** Mix 0 bypasses exactly. At full mix the room is intentionally
  opaque, including behind transparent panel pixels.

Coordinates: right-handed, +X right, +Y up, -Z forward; camera remains inside
the room. Positive pitch looks upward; rotations apply roll, pitch, yaw.
Panel UVs remain oriented top-to-bottom. The room blocks panel pixels behind
walls; the panorama has no finite walls. The reflection is a single analytic
bounce of the panel, not general ray-traced lighting. Camera and panel
trigonometry and lens setup run in the vertex stage; the pixel stage performs
intersection, sampling and compositing. Edge coverage uses a bounded
approximation of the projected pixel footprint, not multisampling.

Independently authored native effect inspired by the supplied skybox audit;
no original shader source or assets were copied. SDR behavior is the
qualification target. This is the first spatial compositor slice, not the
complete Spatial Studio system: multi-plane depth sorting, cubemap atlas,
orbit controller, Sight depth reprojection/relighting, audio/Timeline camera
automation, curved geometry, contact shadows, transparent environment and
HDR are not part of this version.

## Verification

```sh
scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.spatial_studio.effect
```

The real native filter fixture checks exact zero-mix bypass, panel opacity
and transparent/partial/opaque source pixels, independent camera translation
and yaw, live panorama source routing, panorama disconnect fallback, and
floor reflection response. The isolated Linux software OpenGL test does not
qualify physical GPU frame time, Windows/macOS, HDR or interactive OBS GUI.
