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

Node.js 20+ for structural check and generation; no package dependencies or network access. The optional native checker also needs the local Linux libobs SDK, C++ compiler, pkg-config and Xvfb (or a working display for hardware mode).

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

## Source maps and native diagnostics

    node tools/shader-builder/native_cli.cjs pipeline-bundle < tools/shader-builder/examples/persistent-glow.pipeline.json
    bash scripts/check-native-pipeline.sh tools/shader-builder/examples/persistent-glow.pipeline.json
    HS_PIPELINE_HARDWARE=1 bash scripts/check-native-pipeline.sh tools/shader-builder/examples/persistent-glow.pipeline.json

The bundle includes generated effect text and a versioned map of its
stage/body line ranges to JSON pointers. Body lines are one-based
within the decoded body string, not physical JSON file lines. Line
endings normalize to LF. Map ranges are recorded during emission,
not inferred from comments in user code.

The native checker generates an isolated temporary effect and invokes
the real libobs effect compiler. It emits a JSON receipt with success,
native exit status, adapter, generated-effect SHA-256 and diagnostics.
It leaves the original source and installed shader files unchanged.
The process exits nonzero on failure. Contract failures identify the
stage/parameter when known, with no native compile attempted. Compiler
diagnostics include severity, code, message, coordinate space, stage,
JSON pointer and line/column when available. Native effect coordinates
can be mapped to body lines; translated GLSL driver coordinates are
explicitly labeled backend, with no invented body line. Vertex errors
do not blame the pixel body. Unrecognized output fails conservatively.

For tooling that already captures a matching compiler log, the
pipeline-diagnose CLI accepts a JSON object with source, log and
exitCode and returns the parsed receipt. The caller must ensure that
the log belongs to that source; use the native checker for a receipt
bound to the actual generated effect. The diagnostic operation itself
returns zero on a successfully parsed receipt, even when its ok field
is false. The native checker instead returns nonzero on a failed check.
This is an offline compile check, not automatic Apply, resource
admission or actual rendering verification. Native compilation can
emit warnings; passing does not mean arbitrary shader code is safe.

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
    node scripts/test-pipeline-diagnostics.cjs
    bash scripts/verify-pipeline-diagnostics.sh
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-diagnostics.sh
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

The diagnostic probe deliberately compiles broken blur and Draw stages,
checks correct pass attribution and repairs the blur source before
recompiling. Mesa and NVIDIA return real, distinct backend error formats.
The structural invalid-read case is rejected before the native compiler.
