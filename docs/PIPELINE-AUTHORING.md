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

## Import static mpv GLSL hooks

The local CLI can translate a restricted subset of the
[mpv GLSL hook format](https://mpv.io/manual/master/#options-glsl-shader)
into editable pipeline JSON:

    node tools/shader-builder/native_cli.cjs pipeline-import-mpv < local.glsl > imported.pipeline.json
    bash scripts/check-native-pipeline.sh imported.pipeline.json
    node tools/shader-builder/native_cli.cjs pipeline-compile < imported.pipeline.json > imported.effect

Use a new output filename; the original GLSL is never changed.
Two to nine same-size `HOOK MAIN` blocks are supported. Intermediate
blocks must save into unique custom names, with explicit bindings to
`HOOKED` (original OBS input) or previously saved textures. The final
block has no SAVE. Each block is a single `vec4 hook()` body. Named
texture samples, positions and sizes map to the native texture inputs;
intermediates use RGBA32F and linear clamp sampling. Basic vector types,
mix and fract are lowered to native syntax.

This is a small source adapter, not an mpv host, GLSL compiler, general
shader translator, or resizing implementation. Unsupported directives
(including WIDTH/HEIGHT, WHEN, OFFSET, COMPUTE, TEXTURE and PARAM),
other hook points, helper functions, macros and unsupported GLSL
constructs are rejected. No equivalence with mpv color management,
texture orientation for arbitrary coordinate transformations, source
alpha handling or general shader behavior is implied. Review generated
code and validate with libobs before applying; only use shaders you
have permission to use. The original source license still applies.

The native test uses an original two-block opaque SDR fixture and
compares every pixel against an independent CPU result. Mesa llvmpipe
and NVIDIA RTX 2070 SUPER each passed 32,640 pixels, maximum one
8-bit code-value difference. No new runtime, downloaded shader
assets or GPU performance claim. This is currently CLI-only; use
the generated JSON in the existing Pipeline editor.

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

## Reusable local modules

    node tools/shader-builder/native_cli.cjs pipeline-bundle --root tools/shader-builder/examples < tools/shader-builder/examples/modular-glow.pipeline.json
    bash scripts/check-native-pipeline.sh tools/shader-builder/examples/modular-glow.pipeline.json

A pipeline may declare an optional imports array of root-relative JSON
module paths. Stdin commands require an explicit --root directory;
the file-based native checker uses the pipeline file's directory.
Modules may import further modules relative to that same root, not
their own directory. Dependencies are emitted once in depth-first
dependency order; cyclic, missing, duplicate function, traversal and
symlink paths are rejected. The selected root itself may be resolved
to its real path. This is a trusted local authoring format, not a
filesystem sandbox against a concurrently modified project.

A version 1 module has kind "module", optional imports and a functions
array. Each function declares a unique lib_ name, return type,
parameters (name/type) and a single expression. For example:

    {"name":"lib_luma","returns":"float","parameters":[{"name":"rgb","type":"float3"}],"expression":"dot(rgb,float3(0.2126,0.7152,0.0722))"}

Types are float, float2/3/4, int and bool. Expressions may use arguments,
math builtins, constructors, vector swizzles, arithmetic/comparison,
conditional expressions, and previously declared or imported helpers.
No statements, resource declarations, uniforms, preprocessor, global
references, recursion or arbitrary include text. The lexical subset
keeps helpers independent of live state, including when called from
baked passes; actual HLSL types and syntax are checked by libobs.
Arguments supplied by a pass remain subject to its existing resource
and bake contract. Limits: 32 files, depth 16, 64 KiB per module,
512 KiB total module bytes, 128 functions, eight arguments per function.

The bundle and native receipt carry ordered dependency paths and
SHA-256 hashes plus a buildKey derived from the generator ABI tag,
generated effect hash and dependency hashes. It is independent of
the project's absolute path, changes on imported file byte changes,
and ignores unreferenced files. The normalized check output for a
modular source also includes the resolved modules and dependency key.
This is an artifact fingerprint, not a persistent native compiler
cache or permission to skip native validation after an OBS/driver
change. The compiler always resolves and validates imports anew.

The source map includes module function ranges and JSON pointers;
original effect coordinates can identify a module file/expression.
Translated backend errors retain the failing technique but deliberately
omit the exact body pointer when imported helpers could be responsible.
Module expressions emit on one line; bodyLine=1 denotes the generated
expression, not a physical line of the module JSON.

## Conservative native effect conversion

    node tools/shader-builder/native_cli.cjs pipeline-decompile < data/shaders/tests/baked_pass_graph.effect > /tmp/baked.pipeline.json
    node tools/shader-builder/native_cli.cjs pipeline-compile < /tmp/baked.pipeline.json > /tmp/baked.effect
    bash scripts/check-native-pipeline.sh /tmp/baked.pipeline.json

The decompiler accepts the representable native named-pass filter subset:
canonical vertex layout/transform, single pixel function per technique,
one to eight ordered passes, current/previous textures, optional pass
resolution, supported immutable sizing/format/bake descriptors, and
fully specified float slider metadata (including optional label and group).
Linear and point clamp samplers can be renamed to the canonical sampler
names. A read of the current texture of a not-yet-executed pass (or of
the same pass) is rewritten to the explicit previous-frame binding;
the native scheduler gives these references identical semantics.

The importer consumes the complete top-level declaration set, rejects
unknown or unused functions/techniques, unsupported uniforms,
annotations, sampler addressing, noncanonical vertex transforms,
resource omissions, ambiguous sampler references and invalid pass
descriptors. It preserves shader bodies except token-level sampler and
resource rewrites, and does not overwrite input files. Comments outside
pixel bodies and declaration formatting are not retained. The canonical
generated effect is byte-stable after decompile/recompile. This is
strict structural conversion, not a general HLSL decompiler or proof
of equivalence for arbitrary source. Always validate and test the
generated candidate before replacing an effect.

Arbitrary helper functions, module-backed generated effects, global
declarations outside the supported subset, includes/macros, transition
and legacy A/B techniques, and richer native metadata are not yet
convertible. The shipped Etched Glass effect is an example of a
deliberately rejected effect: it has custom helpers and metadata.
No shipped shader is rewritten automatically.

## Typed inspection, numerical debugging and quality variants

The [NZSL AST reflection and transformations](https://github.com/NazaraEngine/ShaderLang/tree/main/include/NZSL/Ast)
and [Lux interpreter](https://github.com/rudybear/lux/tree/master/luxc/debug)
inspire the following independent, local implementations. DreamShader's
custom-pass contract remains the scheduling model. No upstream compiler
code or new graphics backend is imported.

The CLI accepts a JSON request object (not just the pipeline document)
for these operations, with the same optional --root directory:

- pipeline-inspect: source, width, height, sourceBytesPerPixel (4 or 8).
  Returns a typed AST for each module helper, reflected parameters,
  pass nodes and current/previous edges, resource sizes, history bytes,
  logical payload including capture/compositor reserve, default 512 MiB
  budget status and potential numerical risk warnings.
- pipeline-evaluate: source, function (a lib_ name), args (typed JSON
  scalar/vector arguments). Returns float32-approximate output, trace,
  step count and source-located nonfinite events. NaN/Inf values
  serialize as null with explicit events; trace and event counts are
  bounded and function execution has a 100,000-node visit limit.
- pipeline-differentiate: source, function, args and parameter (the name
  of a float or float-vector argument). Returns the value, named input
  and output components, and a Jacobian with output components as rows
  and selected input components as columns.
- pipeline-variant: source and overrides, mapping live relative-size
  pass IDs to {"size":{"divisor":4}} (1/2/4/8). Returns a new editable
  source document, leaving the input untouched. Fixed/baked resources,
  pass ordering, formats, bodies and dependencies cannot be overridden.

The typed analysis is opt-in for the expression module subset: scalar
and vector arithmetic, constructors, swizzles, comparisons, conditionals,
supported math functions and already resolved helper calls. It does not
interpret arbitrary HLSL pass bodies or sample textures, emulate shader
derivatives, or replace libobs semantic validation. CPU rounding,
integer overflow, floating-point domain behavior, conditional evaluation,
and math-library approximations may differ from a driver. Risk warnings
are deliberately conservative, not proofs of invalid output. Resource
inspection matches the native logical payload formula for the supplied
source format; it excludes driver overhead and independent resources.
Changing resolution can change visual output; quality variants are
explicit alternatives, not automatic optimizations.

The material-lab example imports reusable Fresnel, GGX distribution and
Schlick visibility helpers, bakes a fixed 8x8 RGBA32F grid and displays
it using point sampling. These are illustrative material terms, not
full OpenPBR or a physically validated BRDF renderer. CPU evaluation of
64 texel centers was compared to native 240x136 rendering on Mesa and
NVIDIA: maximum 8-bit channel difference 0 and 1 respectively, zero
outliers above one code value. Run:

    node scripts/test-pipeline-analysis.cjs
    bash scripts/verify-pipeline-analysis.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-analysis.sh /path/to/hypershader.so

## Analytic gradients and Jacobians

Inspired by [Lux's forward differentiation](https://github.com/rudybear/lux/tree/master/luxc/autodiff),
the independent differentiator walks our typed expression AST with
dual numbers. It propagates all components of one selected parameter
in a single traversal, including nested helper calls, vector
constructors and swizzles, arithmetic, dot/cross/length/normalize,
reflect, trigonometry, exponential/log/power functions, and supported
piecewise math (min/max/clamp/saturate/lerp/smoothstep). For example:

    node -e 'const fs=require("fs");console.log(JSON.stringify({source:JSON.parse(fs.readFileSync("tools/shader-builder/examples/gradient-lab.pipeline.json")),function:"lib_height",args:[[0.25,0.5]],parameter:"uv"}))' | node tools/shader-builder/native_cli.cjs pipeline-differentiate --root tools/shader-builder/examples

The result is an analytic real-valued float64 approximation, not a
derivative of GPU floating-point rounding. All helper inputs and
outputs must be float scalars/vectors; integer literals are allowed
as constants in floating expressions. Discrete operations, conditional
branches, integer arithmetic, unsupported builtins, singularities,
min/max/clamp/abs kinks, nonpositive power bases, and nonfinite
intermediate results fail explicitly. Errors identify the helper,
module JSON pointer and expression column when available. Execution
is bounded to 100,000 AST node visits. This CPU inspector is not a
full shader debugger or an optimizer. The separate native emission
path below generates derivative shader functions.

The gradient-lab example bakes an 8x8 RGBA32F grid encoding the
procedural height and its two UV partial derivatives. The actual GPU
shader computes central finite differences with epsilon 0.001;
the CPU reference uses analytic differentiation. At 64 texel centers,
expanded to 32,640 RGBA pixel positions per backend, Mesa matched
exactly after 8-bit conversion and NVIDIA differed by at most one
channel code. This verifies the specific smooth height fixture, not
all possible expressions or arbitrary shader programs.

    node scripts/test-pipeline-differentiation.cjs
    bash scripts/verify-pipeline-analysis.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-analysis.sh /path/to/hypershader.so

## Generated analytic shader functions

The optional root derivatives array declares native gradient helpers
from imported typed functions. For example:

    "derivatives": [
      {"name":"lib_d_height","function":"lib_height","parameter":"uv"}
    ]

For a scalar return, the generated function returns a float or float
vector matching the selected parameter width. For a vector return,
specify a zero-based component (the Jacobian row). The signature keeps
all original arguments in order. Use the generated name in native
pass bodies, e.g. float2 g=lib_d_height(v.uv). The helper is emitted
before the pass techniques and has no implicit uniforms or resources.
The original module remains unchanged. Generated names start with
lib_d_ and must not collide with other imported/generated functions.
Generated helpers are not importable by another module in this version.

The compiler lowers supported typed ASTs using forward dual propagation
and scalar temporaries. It supports nested float helpers, constructors,
swizzles, +, -, *, /, sin/cos/tan, exp/exp2/log/log2, sqrt/rsqrt,
pow, atan2, dot/cross/length/normalize, reflect and lerp. Identical
pure temporary expressions are reused and unreachable temporaries
removed. It does not reassociate expressions, assume fast math, fold
arbitrary HLSL, or automatically replace native finite differences.
Unsupported operations (including discrete operations, conditionals
and piecewise min/max/clamp) fail before emission. As with ordinary
shader math, callers must ensure valid runtime domains: nonzero
denominators/norms, positive log/power/sqrt inputs and avoidance of
atan2 branch cuts. The CPU differentiator can check representative
inputs, but emission does not insert runtime domain guards or prove
the domain. Bounds: 16 declarations, 8192 AST visits and 2048
constructed temporaries per helper, 512 KiB total generated code.

Inspect includes the derivative declarations; bundles map generated
ranges back to /derivatives/N without inventing original body line
numbers, and include constructed/retained temporary counts. Build
keys incorporate the resulting effect and transitive module bytes.

The analytic-gradient-lab and vector-gradient-lab examples compare
generated native derivatives against the independent CPU Jacobian
evaluator on 64 texel centers each. Both baked RGBA32F fixtures
render through libobs; maximum 8-bit error on Mesa was zero and on
NVIDIA one code value over 32,640 output pixels per fixture/backend.
The original finite-difference and material fixtures remain tested.
These are bounded numerical comparisons, not speed benchmarks or
proof of correctness for all input domains.

    node tools/shader-builder/native_cli.cjs pipeline-compile --root tools/shader-builder/examples < tools/shader-builder/examples/analytic-gradient-lab.pipeline.json
    node scripts/test-pipeline-derivative-emission.cjs

The native Pipeline tab uses the same source contract; edit the
derivatives array and Build + validate. The actual isolated OBS dock
probe builds and validates an effect using a generated derivative.

## Exact constant folding and generated-artifact caching

Set the root field "optimization": "exact-constants" to opt into
constant folding of typed local module expressions. The optimizer
uses the original AST source ranges and replaces only closed scalar
float arithmetic (+, -, *, / and unary sign) with nonzero, normal
binary32 operands/results. It checks exact arithmetic using integer
multiples of the smallest binary32 subnormal, not merely a rounded
JavaScript result. Integer arithmetic, transcendental intrinsics,
zero/signed-zero results, subnormals, overflow, inexact calculations,
NaN/Inf and variable-dependent identities are left untouched. No
reassociation, fast-math identities or arbitrary native HLSL rewrites
are performed. Module source files and derivative generation inputs
are unchanged. The candidate module is reparsed and native
validation remains necessary. Inspect and bundle report fold counts
per helper. Default generation has no constant folding.

The optional --cache DIRECTORY argument on pipeline-compile and
pipeline-bundle reuses generated text and source maps across runs.
Choose an existing, trusted, owner-controlled local directory:

    mkdir -m 700 /tmp/my-private-pipeline-cache
    node tools/shader-builder/native_cli.cjs pipeline-bundle --root tools/shader-builder/examples --cache /tmp/my-private-pipeline-cache < tools/shader-builder/examples/optimized-glow.pipeline.json

The cache uses a dedicated hypershader-pipeline-v1 subdirectory.
Every request first resolves and validates current source/pass
contracts and transitive imports. The lookup key includes normalized
inputs, original dependency hashes, derivative requests, optimization
policy, generation-engine source hashes and Node/V8 identity.
Generated code and maps are stored in a single checksummed receipt
using a private temporary file and atomic replacement. An invalid
or corrupt receipt is regenerated; unsafe paths/permissions and
unwritable storage bypass caching. Cache hit/miss/bypass status is
available in bundle output. Entries are limited to 4 MiB each;
best-effort pruning keeps the latest 32 entries within 64 MiB.
Only owned, regular cache-key files in the dedicated subdirectory
are pruned. Unrelated files and symlinks are not modified.

This cache is for trusted local storage, not a security boundary
against malicious same-user writers or concurrent directory changes.
Checksums detect accidental corruption, not authenticated provenance.
The POSIX ownership/permission checks and frontend path are qualified
on Linux. This is NOT a native GPU binary cache: it never stores a
native validation receipt or skips native OBS compilation. For small
pipelines hashing/IO may cost more than regeneration; no speedup
is claimed without benchmarking.

In the native Pipeline tab, enable Reuse generated code (local cache)
to use the per-user cache directory. It is unchecked by default.
The Build + validate action reports cache status and still submits
a new private native validation even on a cache hit. Source documents
and installed effects are not overwritten by the cache.

The optimized-glow fixture compares an uncached unoptimized native
effect against the cache-hit optimized effect across 13 frames per
backend with moving input, feedback, parameter changes, resize and
mixed alpha. Mesa and NVIDIA matched all RGBA bytes and runtime
pass counts. These tests qualify the fixture and the cache contract,
not arbitrary floating-point transformations.

    node scripts/test-pipeline-optimization.cjs
    node scripts/test-pipeline-cache.cjs
    bash scripts/verify-pipeline-optimization.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-optimization.sh /path/to/hypershader.so

## Reusable physically based material helpers

The independent modules/pbr.json library extends the original material
lab without changing its material behavior. It provides typed public
functions and five small arithmetic helpers for a direct-light isotropic
GGX metallic/roughness BRDF: perceptual roughness squared to microfacet
alpha, stable GGX normal distribution, height-correlated Smith visibility, Schlick
Fresnel, a dielectric F0 of 0.04 blended toward base color for metals,
and a Lambert diffuse lobe attenuated by metalness and Fresnel.
Roughness is clamped to 0.12..1 to bound the specular peak; normalized
cosines and material controls are clamped to 0..1. The visibility
denominator has a 1e-6 floor. Integer powers in GGX roughness,
distribution, Fresnel and clearcoat use explicit bounded multiplication
in pure expression helpers rather than generic `pow` calls. The
layered rim uses multiplication in its canonical pass body as well.
The clearcoat approximation adds a fixed-roughness (0.2) dielectric lobe and attenuates the base lobe by
incident and outgoing coat Fresnel. Coat weight zero reproduces the
uncoated base. The display helper uses component-wise x/(1+x) for
nonnegative radiance. No upstream material implementation is copied.

Call lib_pbr_base(color,metal,rough,nl,nv,nh,vh) or lib_pbr_coated
with the additional coat argument. These return BRDF values, not
radiance; use consistent unit normal, view, light and half vectors,
restrict light/view to the upper hemisphere, and multiply by incident
light radiance and N dot L. The lower-level distribution/visibility
helpers require valid alpha-squared from lib_pbr_alpha2. RGB inputs
are interpreted as working-space linear values; callers own color-space
conversion. The example works in the OBS filter's supplied sample
space and is not a calibrated color-management pipeline.

Two ready-to-compile local examples (open their JSON in Pipeline Studio):

- pbr-lab.pipeline.json: fixed 8x8 baked RGBA32F material swatch
  varying roughness, metalness and coat; point-sampled Draw.
- pbr-sphere.pipeline.json: live full-resolution RGBA16F direct-lit
  sphere over the input, using unpremultiplied source RGB as albedo,
  with grouped Mix, Metalness, Roughness, Clearcoat, Light Angle and
  Light Intensity controls. The result retains source alpha and
  preserves the input outside the sphere. Mix zero is the dry path.
  It is a procedural surface visualization, not scene geometry.

    node tools/shader-builder/native_cli.cjs pipeline-compile --root tools/shader-builder/examples < tools/shader-builder/examples/pbr-sphere.pipeline.json
    node scripts/test-pipeline-pbr.cjs
    bash scripts/verify-pipeline-pbr.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-pbr.sh /path/to/hypershader.so

The CPU tests compare base and coat against independent double-
precision formulas, verify reciprocity of the base, coat-zero
identity, finite boundary values, and normal-view white-furnace
quadrature (12 uncoated reference configurations, 8192 midpoint
samples each; maximum integrated reflectance 0.999633, with actual
typed-evaluator spot checks). The full coated model is not furnace-
qualified. The native lab compares 64 texel centers expanded to
32,640 output pixels per backend: Mesa max channel delta 0 and NVIDIA
1, no outliers above one 8-bit code. The native sphere test checks six
registered controls with observable changes, exact dry and transparent
frames, and premultiplied partial alpha within one code value.

This is a bounded direct-light material library, not full OpenPBR
conformance or a complete BSDF. It does not yet implement anisotropy,
sheen, transmission, subsurface, thin-film interference, multi-
scattering compensation or environment-light integration. The coat
model is an approximate layering heuristic. No physical correctness
claim is made outside the tested configurations.

## Editable typed expression graphs

The Expressions tab uses the same typed module AST as the CPU inspector
and derivative generator. Enter an imported lib_ helper in the function
field, then Load expression. Each node displays its kind and type.
Connections represent ordered AST inputs, not render-pass resources.
Select a node to change a literal, variable, call name, operator or
swizzle using Change node. Copy into node replaces that subtree with
a copy of another compatible subtree (not a mutable shared reference).
Ancestor-to-descendant copies are rejected. Reset override restores
the original library expression.

The pipeline JSON owns all visual edits:

    "expressionOverrides": [
      {"function":"lib_height","sourceSha256":"<original module SHA-256>","expression":"uv.x*0.5"}
    ]

The CLI operations pipeline-expression-graph (source, function) and
pipeline-expression-edit (source, function, revision, edit) accept
the usual --root. The graph receipt includes stable per-revision AST
path IDs, types, tokens, edges and original source ranges. Edits use
{node,value}, {node,copyFrom}, or {reset:true}. The revision is a
canonical hash of the current pipeline and resolved dependencies.
The compiler verifies it before editing, validates the entire
candidate module set, and compares the reparsed AST against the
intended edited tree, including types. Invalid requests never return
an edited source document.

The original module bytes are never changed. Overrides are bound to
their module's original byte digest and rejected when that file
changes. To recover a stale override, remove its entry from the JSON,
then reload the graph (review the changed library before reapplying).
Other imports are resolved and type-checked on every edit. The
effective expression participates in code generation, differentiation,
optimization, cache identity and CPU evaluation. Generated source
maps and diagnostics for overrides use the <pipeline> source label
and /expressionOverrides/N/expression pointer.

The current canvas is an editable expression tree, not a free-form
DAG editor: it supports token changes and compatible subtree copies
but not arbitrary node insertion, function signature editing, texture
sampling graphs or dragging render-pass connections. Edits update the
unsaved pipeline draft; explicit Save persists them. Native Build +
validate remains required before applying any generated shader.

The isolated OBS probe checks load, literal edit, invalid edit
rejection, copy, reset, unchanged library and native compilation of
the changed draft (including its generated derivative, optimization
and cache). The native analysis fixture edits the procedural height
coefficient from 0.25 to 0.2 via the expression graph API, regenerates
the derivative and compares against CPU evaluation at 64 texel
centers. Mesa and NVIDIA rendered 32,640 pixels each with maximum
8-bit difference zero and one respectively. The edited reference
differs from the original.

    node scripts/test-pipeline-expression-graph.cjs
    bash scripts/verify-pipeline-analysis.sh /path/to/hypershader.so

## Native OBS Pipeline tab

Build with ENABLE_QT=ON, ENABLE_FRONTEND_API=ON and
HYPERSHADER_NATIVE_GRAPH=ON. The optional Pipeline tab lives in the
existing Shader Builder dock beside Graph and Particles. No separate
renderer or service is required. Node.js 20+ must be on the OBS process
PATH; all compiler source is embedded in the plugin and staged in a
private temporary directory only on request.

- Open an existing pipeline JSON (its directory becomes the import root)
  or edit the starter JSON. Save explicitly to preserve source.
- Inspect at a chosen output extent and source precision: pass table,
  connection diagram, typed IR, numerical risk warnings and logical
  graph memory. Solid connections are current-frame dependencies;
  dashed connections are previous-frame feedback. Selecting a pass
  in the diagram selects its table row.
- Select a live relative-size pass, choose a divisor and Create variant
  to update the unsaved source draft. Inspect again after edits.
- Evaluate a lib_ helper with JSON arguments to view the CPU result
  and trace. Enter a parameter name and click Differentiate to inspect
  the analytic Jacobian; invalid requests clear the prior trace.
- Convert a supported .effect into a new unsaved source document.
  The input effect remains untouched.
- Build + validate transfers generated code to the existing managed
  Builder draft and private filter compiler; only explicit Apply in
  Builder changes a scene instance.

The JSON source is authoritative. The connection diagram is a reflected
view with selection, not arbitrary render-pass rewiring. The separate
Expressions tab edits typed helper trees in the pipeline draft.
Results clear on edits. Compilation uses a bounded asynchronous
subprocess, disables editing until it completes, and cannot transfer
a late result into Builder after the user leaves the tab. Imported
module files remain separate; the tab does not edit or save them.
The standalone Native Graph Studio continues to use its existing
single-pass graph document model.

Linux Qt/OBS frontend test:

    bash scripts/verify-pipeline-dock-obs.sh /path/to/hypershader.so

The isolated OBS probe exercises module load, reflection, connection
canvas and feedback, selection-driven variants, CPU traces, analytic Jacobians,
expression editing, invalid
source preservation, and actual managed native validation. The existing
Graph and Particle Studio probe is also run as a regression.

## Source contract

- Root: version 1, kind "pipeline", optional parameters, imports, derivatives, optimization and expressionOverrides, one to eight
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
  clamp; textureSampler is linear clamp. Use explicit module imports at the document root; no custom globals,
  preprocessor directives or quoted literals in body strings.
- Baked passes cannot read graph textures or reference source, time,
  frame, audio or editable controls. This is a conservative lexical
  check on the supported body subset, not general semantic analysis.

The compiler checks unknown fields, identifier collisions, sizes,
formats, ordering, read declarations, body brace balance and obvious
dynamic bake dependencies before native emission. It is not an HLSL
parser, a sandbox, or a proof that arbitrary shader code terminates.
Use trusted source only. Native compilation, runtime resource admission
and actual pixel tests remain necessary. This first slice targets
filters only; transition pipelines, arbitrary graph rewiring, automatic
sorting, general graph-to-text migration and shader reflection are not yet
implemented. Existing visual graph documents and their compiler remain
unchanged. The repository CLI is also used by the optional embedded Pipeline tab.

## Verification

    node scripts/test-pass-authoring.cjs
    node scripts/test-pipeline-diagnostics.cjs
    node scripts/test-pipeline-modules.cjs
    node scripts/test-pipeline-migration.cjs
    bash scripts/verify-pipeline-migration.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-migration.sh /path/to/hypershader.so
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

The modular glow example imports two dependent helpers and passes the
same actual native bright/trail/fade/dry/transparent fixture on both
Mesa and NVIDIA. Static tests check dependency invalidation, root
relocation, cycles, symlinks, missing imports and expression restrictions.

Migration tests compare original and regenerated effects through the
real filter scheduler: baked, fixed RGBA32F, ordered three-pass, and
persistent glow fixtures, 13 frames each per backend (1,697,280 RGBA
pixel positions per backend), including moving input, mixed alpha,
resize, slider changes where applicable, exact baked/live/hit counts,
and original slider label. Mesa and NVIDIA OpenGL returned byte-identical
pixels across these comparisons. Static negative tests reject unsupported
forms. This qualification is limited to these fixtures and tested states.

## Ordered SDR material layers

`examples/modules/material-layers.json` supplies pure typed RGB blend
functions: normal, add, multiply, screen, overlay, subtract and difference.
Each takes (base, layer, opacity). RGB and opacity are clamped to [0,1];
blend the result with the clamped base by opacity. Opacity is a layer weight,
not surface alpha. Callers own working-space conversion, masks and final
premultiplication. This is an SDR artistic compositor, not a physical BSDF.
Build a stack by nesting the calls in bottom-to-top order. For example:

    lib_layer_screen(lib_layer_multiply(base, grain, textureWeight), rimColor, rimWeight)

The `layered-material-lab.pipeline.json` baked reference verifies all seven
modes and ordering against an independent scalar reference.
`layered-pbr-sphere.pipeline.json` uses the existing PBR lighting, then a
normal-mixed spatial gradient, overlay procedural grain and screen-mixed
Fresnel rim in one material pass. Three new independent strength controls
are grouped under Layers. Zero weights restore the original PBR calculation;
global Mix zero and transparent/outside-sphere pixels remain dry.
No displacement, background warp or separate per-layer framebuffer is added.

Open the pipeline JSON in Pipeline Studio or compile it as usual:

    node tools/shader-builder/native_cli.cjs pipeline-compile --root tools/shader-builder/examples < tools/shader-builder/examples/layered-pbr-sphere.pipeline.json
    node scripts/test-pipeline-layers.cjs
    bash scripts/verify-pipeline-layers.sh /path/to/hypershader.so
    HS_PIPELINE_HARDWARE=1 bash scripts/verify-pipeline-layers.sh /path/to/hypershader.so

Qualification on 2026-12-12: Mesa llvmpipe and NVIDIA RTX 2070 SUPER
each compared 64 independent samples expanded into 32,640 real libobs
pixels (max channel delta 0 and 1 respectively, zero outliers above one).
The live sphere registered nine controls; all three layer weights visibly
changed pixels independently, returning to the original values restored
the image exactly, and the existing dry/alpha checks passed on both.
The general shader-builder JS regression suite passed. No new host runtime,
dependency or upstream Lamina code was imported. Reordering is currently
authoring-time, not a drag-and-drop runtime layer editor.

### Portable material stack v1

The opt-in Material Stack Studio in Droplette Music exports the same strict
JSON structure accepted by hypershader's offline compiler. Start from
`tools/shader-builder/examples/material-stack.json` (identical fixture in
Droplette's material-layers experiment):

    node scripts/compile-material-stack.cjs --pipeline < material-stack.json > stack.pipeline.json
    node scripts/compile-material-stack.cjs --effect < material-stack.json > stack.effect

The first output can be opened in Pipeline Studio with
`tools/shader-builder/examples` as its module root; the second is a native
effect ready to load directly. This is an opaque artistic color swatch, not
a PBR/geometry/refraction model or a source-preserving filter. For the latter
use the separately packaged Layered Material Sphere preset.

The document has exactly version=1, kind="material-stack", base (three
finite working-space RGB numbers in [0,1]), and layers (0–8 entries in
bottom-to-top order). Each layer has name (1–60 characters, nonblank, no
control characters; never inserted into shader source), enabled, mode
(one of the seven SDR modes), color (three RGB components), opacity and
audio (finite [0,1]), and mask ("uniform", "vertical", "rim", "grain").
Unknown fields, invalid values, and oversized stacks fail closed. Disabled
layers are skipped. Each enabled layer contributes independently adjustable
native opacity and audio-response controls; reorder/mode/color/mask changes
require recompilation.

Canonical coordinates u,v are bounded to [0,1], v increasing top to bottom.
The masks are 1, v, (1-sqrt(1-saturate(4*dot(uv-0.5,uv-0.5))))^2, and
0.5+0.5*sin(64*u)*sin(64*v), respectively. Effective weight is
opacity * mask * (1-audio+audio*clamp(envelope,0,1)). The native envelope
is the existing audio_envelope uniform; the studio supplies a manual
preview value. No live audio or new runtime dependency is installed by
the authoring tool.

2026-12-12: both native backends rendered the portable fixture at 64 sample
centers (8x8 live fixture expanded to 32,640 pixels); Mesa and RTX 2070
SUPER each had maximum 8-bit channel delta 1, zero outliers. The browser
implementation independently checked the same formulas at multiple UV and
envelope values. A serialized swatch is not a calibrated cross-device
color-management or full 3D material contract.

### Apply a portable stack to live video

For an artistic SDR color filter (rather than an opaque swatch):

    node scripts/compile-material-stack.cjs --filter --effect < material-stack.json > stack-filter.effect

Load the resulting effect using hypershader Filter's shader-file picker.
Use `--filter --pipeline` for the editable pipeline representation.
The existing source RGB, unpremultiplied and clamped to SDR [0,1], replaces
the portable preset's base RGB. The ordered layers and spatial/audio
masks remain the same; the base color from the studio is intentionally
not used in filter mode. Final RGB is premultiplied by the input alpha.
The global Mix control defaults to 100%; zero is dry. Empty/entirely
disabled stacks return the source without evaluating any blend operation.
This is full-frame color styling, not semantic segmentation, geometry,
or HDR color management. No background displacement or UV warp is
performed. Apply a separate matte upstream if selective styling is needed.

Native verification on 2026-12-12 used the installed libobs module:
both Mesa llvmpipe and RTX 2070 SUPER passed observable styling, exact
8-bit dry and restored frames, exact transparent frames and preserved
partial alpha/premultiplication. The CPU authoring tests cover empty
stacks, CLI arguments and both compilation targets. Live audio input
delivery was not independently exercised by this filter probe.
