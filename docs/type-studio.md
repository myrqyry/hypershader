# Type Studio — live material typography

Type Studio is a native OBS input source in Qt-enabled HyperShader
builds (`ENABLE_QT=ON`), independent of the optional shader-builder
graph editor. It uses locally installed fonts; it does not bundle fonts,
download resources, or require the SdfFontDesigner application. The
ordinary render-only/headless module remains free of the Qt dependency.
The companion Video Fill filter can also process other transparent
OBS text and graphic sources in the render-only build.

## Use in OBS

1. Add **HyperShader: Type Studio** from the Sources menu.
2. Enter text and choose an installed font using the OBS font picker.
3. Choose Solid, Gradient, Brushed metal, Neon or Cell pattern.
4. Adjust Fill, Accent, Outline color, Weight, Outline, Glow, Material
   animation speed and Cell density.

The source defaults to a transparent 1024 × 256 SDR canvas, a 48-pixel
margin and centered word-wrapped text. Layout controls allow dimensions
128–2048 × 128–1024, alignment, margin, letter spacing and shrink-to-fit. Font size is interpreted in
pixels (12–160); long text can wrap or clip. Negative Weight thins
the glyphs; positive Weight grows them. Outline and glow are in canvas
pixels, not display pixels after an OBS scene transform. The cell
material is a procedural pattern, not a reaction solver.

For **video lettering**, add a HyperShader filter to Type Studio and
select **Type Studio - Video Fill**. Bind Fill Source to a separate
OBS video source, image or scene that does not contain the filtered
text source. Cover, Contain and Stretch control aspect fitting;
Zoom and offsets position the fill. The filter preserves the original
glyph coverage, including antialiased edges. Missing/out-of-bounds
or transparent fill pixels retain the underlying text proportionally.
Fill Mix zero is dry bypass.

For **living typography**, add the existing Living Field HyperShader
filter. Its Gray–Scott and excitable media simulations evolve inside
the glyph coverage; Simulation rate zero freezes the field.
Its existing audio-excitation controls are available when assigning
an audio input, but audio response on real text has not been measured.
See [Living Field](living-field.md) for the complete graph controls.

## Rendering and lifecycle

Qt rasterizes the selected system font and lays out the entire text
block on a background worker. Two separable squared Euclidean
distance transforms encode the nearest inside/outside pixel distances
in a single signed R8 field, clamped to +/-48 pixels. The field is
uploaded once for a successfully completed text/font revision.
A single pending layout slot supersedes obsolete edits; a stale worker
result is not published. Render uses a try-lock to consume the ready
result and retains the previous text while the new revision builds.
Worker shutdown joins before releasing graphics resources.

Material, weight, outline, glow, palette and animation controls do not
request another layout. The default distance texture is 256 KiB; static material shading is a
single GPU pass. Brushed metal samples neighboring
distance values for bevel lighting. Straight RGB output is blended
with explicit separate alpha factors. This is a raster-derived SDF
for a laid-out text block, not an outline-generated MSDF glyph atlas,
an infinite-resolution vector text renderer.
The binary raster boundary approximates the antialiased contour.

## Qualification and scope

Run the native Qt/libobs regression:

    scripts/verify-type-studio.sh /path/to/qt-enabled/hypershader.so /path/to/data

Set HS_TYPE_CURRENT_DISPLAY=1 for a suitable current X11 display
rather than Xvfb; HS_TYPE_TMPDIR can point at a spacious volume.
The test checks real glyph rendering, native controls, five distinct
materials, animated material and weight/outline/glow without layout
regeneration, latest-edit publication, font changes, named live video
fill, dry fallback, persistent living-glyph evolution/freeze and empty
text transparency. The main catalog also checks the standalone
Video Fill shader. The text probe needs a Qt-enabled module; the
existing shared native catalog workflow intentionally builds without Qt.

Inspired by [SdfFontDesigner](https://github.com/aiekick/SdfFontDesigner)
and its publicly available MIT-licensed shader examples; this is an
independent implementation. No example source, font maps or assets
are copied. Font embedding/export, imported TTF/OTF file management,
true MSDF atlas generation, bitmap font export, HDR and Windows/macOS
qualification are future work.

The full 13-check native probe passed both Mesa software OpenGL and
NVIDIA RTX 2070 SUPER OpenGL on Linux, with the Qt 6.4.2/OBS 32.2.0
development build. The standalone video-fill catalog contract passed
as well. These are isolated rendering and lifecycle tests, not
live production scene qualification or a render-budget benchmark.

A separate Windows-volume staging rehearsal copied the Qt module and
its runtime data. Both Type Studio effect files matched the committed
bytes, and the staged module passed all 13 native checks. Release
source-export (269 included data files), shared CI contracts and
README link checks passed. This was an isolated staged install, not
replacement of the user's running OBS plugin.


## Layout and glyph animation

Layout changes regenerate the distance texture off the render thread.
A single uploaded revision publishes canvas dimensions and its matching
texture. Select Wave, Bounce or Pulse to use shaped Qt glyph runs with
independent raster-derived SDF tiles packed into a bounded 2048-square
atlas. The renderer draws each visible tile with a staggered phase;
motion amount zero pauses the motion without another layout build.
This is a per-layout atlas (not a reusable outline-generated MSDF cache).
Up to 128 visible outline glyphs are supported; atlas overflow, oversized
text and underline/strikeout fall back to the static block renderer.
Complex script shaping is supplied by Qt; animated color emoji and
arbitrary decorations are not qualified.

The expanded native test failed the canvas/alignment and glyph motion
assertions before implementation. All 16 checks subsequently passed
on Mesa and the RTX 2070 SUPER OpenGL driver, including the previous
live video and reaction-diffusion paths. Expanded staging, individual
bounce/pulse and fit edge cases, MSDF and export remain unqualified.
