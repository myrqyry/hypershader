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

## Face Accessories

Choose **Face Art / Face Accessories** on the same tracked source. Select Round
Glasses, Horns, Halo, Orbit Sparks, Top Hat or Custom Sticker. Adjust scale,
horizontal/vertical offsets, opacity and color. Set Activation to Mouth Open
and adjust the opening threshold for an expressive reveal, including animated
orbit sparks.

The procedural shapes are rendered as bounded 3D fields with surface normals
and lighting, using a local orthographic head frame derived from the tracked
eye corners and forehead/chin landmarks. Yaw and roll affect their projection.
A custom transparent PNG is projected onto an oriented head plane, not a
static screen rectangle. Select it through Custom Accessory Texture. The
texture aspect ratio is preserved and missing textures bypass. Use separate
HyperShader filters for simultaneous paint/accessory designs. Save each
filter's settings in the OBS scene; the existing shader builder can open and
edit the native effects. The built-in designs are selectable reusable presets
within the two Face Art shaders; they do not create distinct plugin types.

The renderer does not infer metric camera calibration, occlusion, or track
multiple faces. The procedural accessories are 3D; custom stickers are planar.
Arbitrary imported GLB/VRM head attachments remain a separate native-model
integration, not a feature of this shader.

For new custom shaders, include `face_atlas.glsl` after declaring the five face
uniforms above. `hs_face_art_uv(screen_uv)` returns atlas UV in RG and valid
coverage in B. The local shader-authoring context describes this API as well.

```sh
scripts/verify-face-accessories-obs.sh
scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data filter.face_accessories.effect
```

The synthetic GPU fixture checks five distinct procedural shapes, yaw/roll,
mouth-open activation and loss, animated motion, custom-plane projection,
missing texture and associated-alpha bounds. The real Sight test accepts
either Face Art effect; for accessories use a portrait with headroom to allow
the hat and halo to appear. Live-camera quality, HD/4K physical-GPU cost and
non-Linux drivers require separate qualification.
