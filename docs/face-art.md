# Face Art

Add **HyperShader Filter** to a camera or video source and choose **Face Art /
Face Paint**. Select an operational Face Mesh model, or use a Sight Tracking
filter in Face mode on the same source and choose its published tracking channel.
Sight's overlay can remain off; HyperShader reuses the existing landmarks rather
than running a second model.

Choose Electric Chevrons, Constellation or Warpaint for a ready-to-use design.
Strength, paint color and preservation of facial shading are adjustable.
For your own design select Custom Texture, set the Face Art Texture channel
to Image and choose a transparent PNG. Use the installed
[face atlas guide](../data/face-art/face-atlas.svg) as a 1024×1024 canvas:
paint on a separate layer, hide the guide before export and keep the UV layout.
A live texture source may also be selected; the texture should supply straight
RGB and alpha. Missing textures, absent tracking and zero strength bypass the
effect; the background and source alpha are preserved.

The atlas is an original deterministic planar parameterization of HyperShader's
existing 468-point triangulation. It is deliberately not MediaPipe's canonical
OBJ UV layout. Each live triangle raster stores its ID and barycentric weights;
the effect reconstructs atlas coordinates through the stable landmark lookup.
Art follows local triangle deformation, not the face bounding rectangle. The
guide is regenerated with `python3 scripts/generate-face-atlas.py`; the generator
checks boundary topology and nondegenerate consistent triangle orientation.

This is a single-face, screen-space geometric material. It is not true depth
occlusion, skin/eye segmentation or a 3D scene renderer. Extreme profile views,
hands in front of the face and poor tracking may show paint where skin is not
visible. It adds no model or network dependencies.

## Shader authoring

- `hs_face_uv`: 468×1 RGBA32F landmark-indexed immutable atlas coordinates (RG).
- `hs_face_uv_ready`: one when the current surface and atlas are usable; gate
  reads on this and `hs_face_present`.
- `hs_face_surface` and `hs_face_triangles`: existing 256×256 barycentric map
  and 898×1 triangle-index lookup. Sample with integer Load, not linear
  interpolation across triangle IDs.

Use normalized barycentric weights to reconstruct the atlas coordinate from
the three vertices. The host allocates the tiny atlas lookup only when a shader
requests it. Custom shaders can reuse the same data with their own materials,
images or procedural animation.

## Verification

```sh
python3 scripts/generate-face-atlas.py --check
scripts/verify-face-paint-obs.sh
scripts/verify-face-surface-obs.sh
scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.face_paint.effect
```

The real-provider test `scripts/verify-face-art-sight.sh` accepts the installed
Sight module, its data, candidate HyperShader module and data, a local Face
Landmarker task and runtime, the Face Paint effect, a 256×256 RGBA portrait,
and a transparent PNG. It checks real model observations, actual rendered
pixels, input controls and provider loss; there are no face images or weights
in the repository. The independent GPU fixture covers deformation, three
built-in designs, missing texture, transparent decal and alpha composition.
