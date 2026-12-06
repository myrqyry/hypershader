# Declarative native pipeline authoring

Inspired by [DreamShader's custom pass documents](https://github.com/TypeDreamMoon/DreamShader/blob/main/Docs/language-v2/passes.md),
this headless authoring tool generates the existing native filter effect
contract from a versioned JSON document. It does not import DreamShader
code, run Unreal, add a renderer, or implement DreamShaderLang.

The editable JSON source is authoritative; the emitted effect is a
deterministic build product. HLSL pixel bodies remain ordinary native
effect code. The normalized intermediate representation makes pass order,
size, format, bake policy and resource dependencies explicit.

## Use

Node.js 20+; no dependencies or network access.

    node tools/shader-builder/native_cli.cjs pipeline-check < tools/shader-builder/examples/persistent-glow.pipeline.json
    node tools/shader-builder/native_cli.cjs pipeline-compile < tools/shader-builder/examples/persistent-glow.pipeline.json > /tmp/persistent-glow.effect

The check command prints the normalized IR (including derived order);
the compile command emits native source. Both reject invalid documents,
exit nonzero and print a stage-qualified diagnostic on stderr; neither
writes a file itself. Shell redirection truncates its target before the
command starts: generate to a new temporary file and replace a working
effect only after compilation and validation succeed. The IR is a
receipt, not an editable source document.

Open the generated code in the existing Shader Builder or copy the
effect into a private shader folder inside the plugin data directory
and select it on a filter. Build + validate with real libobs before
applying it to a live source. The example provides a persistent
half-resolution bright-pass trail, quarter-resolution blur and
full-resolution alpha-preserving composition.

## Source contract

- Root: version 1, kind "pipeline", optional parameters, one to eight
  ordered passes and one draw object.
- Each pass: unique lowercase id (1–24 characters), size (divisor
  1/2/4/8 OR paired width and height 1–8192), format (source, rgba16f,
  rgba32f), optional boolean bake, explicit reads array and body string.
- A read names a pass and frame (current or previous). Current must
  target an earlier pass. Previous can target any pass, including self.
  Draw can read any current or previous result. No implicit feedback.
- Parameters: up to 64 named float sliders with finite default, min,
  max and step. All values must lie in their specified ranges.
- Body: native statements returning float4, with input VertData v.
  Use v.uv, image, hs_resolution, hs_graph_output_resolution,
  hs_graph_frame, hs_time, hs_delta_time, audio_envelope,
  audio_beat_phase and audio_beat_confidence. Every named pass exposes
  hs_pass_ID, hs_pass_ID_previous and hs_pass_ID_resolution. Texture
  reads must correspond to explicit dependencies. dataSampler is point
  clamp; textureSampler is linear clamp. There are no imports, custom
  globals, preprocessor directives or quoted literals in body strings.
- Baked passes cannot read graph textures or reference source, time,
  frame, audio or editable controls. This is a conservative lexical
  check on the supported body subset, not general semantic analysis.

The compiler checks unknown fields, identifier collisions, sizes,
formats, ordering, read declarations, body brace balance and obvious
dynamic bake dependencies before native emission. It is not an HLSL
parser, a sandbox, or a proof that arbitrary shader code terminates.
Use trusted source only. Native compilation, runtime resource admission
and actual pixel tests remain necessary. This first slice targets
filters only; transition pipelines, visual editing, imports, automatic
sorting, graph-to-text migration and shader reflection are not yet
implemented. Existing visual graph documents and their compiler remain
unchanged. The new commands are repository CLI tools, not embedded
native dock actions.

## Verification

    node scripts/test-pass-authoring.cjs
    bash scripts/verify-pass-authoring.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pass-authoring.sh /path/to/hypershader.so

The test generates real native effects from JSON and loads them through
the production scheduler. It verifies exact full-float constants,
explicit previous-frame history, both bake slots, byte-identical
unbaked comparison, reload and resize. The glow example is rendered
through the filter with bright/dark/transparent input and user control
changes. Both Mesa and NVIDIA Linux OpenGL passed. Static contract and
existing graph compiler tests are included in Linux CI; hardware and
native render probes are local opt-in tests.
