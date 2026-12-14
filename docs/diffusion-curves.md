# Editable diffusion curves

An optional local authoring tool for Diffusion Studio. It creates editable
cubic curves from opaque raster artwork and supports analytic native source
export, offline harmonic reconstruction, progressive native GPU filter
export, and texture-backed artwork updates. No cloud service, API keys or
additional native OBS inference dependencies are required.

## Launch

From the repository root, with NumPy, OpenCV, Pillow and PyQt6 installed:

    python3 tools/diffusion_curve_editor.py

For an isolated optional Python environment, install
tools/requirements-diffusion-curves.txt into a virtual environment.
The headless commands do not require PyQt6.

Open a curve JSON or trace a local image. Choose a curve, drag its endpoints
and handles, and edit the four color swatches (start/end, left/right).
Add/delete curves, toggle the handle overlay, and save a new document.
The preview updates after dragging; the trace and preview computations
are local CPU operations in the standalone editor. Large image tracing
can temporarily block its UI. No OBS render-thread work is added.

The native source export does not contain the original raster image.
To use it in OBS, create/select a HyperShader source, open the exported
.effect with the Builder's Open File, Validate Native Shader, then Apply
to the selected source. Builder stages its own managed revision.
Alternatively place an explicitly exported effect under the user's
authorized plugin data directory and use the native shader-file picker.
An arbitrary external file is intentionally not accepted by the native
loader. This tool does not write into the installed plugin or scenes.
Keep the original JSON for future editing. Initial exports exclusively
create new files or bundle directories. The separate Publish atlas edits
action explicitly replaces only the constraint image in a compatible
existing bundle, after confirmation. It does not modify the shader,
original document or OBS scene collection.

## CLI

    python3 tools/diffusion_curves.py vectorize image.png artwork.json
    python3 tools/diffusion_curves.py render artwork.json preview.png --width 640 --height 360
    python3 tools/diffusion_curves.py export artwork.json source.artwork.effect

Vectorize accepts --threshold, --tolerance, --sample-offset and --limit.
The v1 JSON contains version, aspect and 1–32 curves. Each curve has four
normalized cubic points and two RGB colors on each side. All values
must be finite and within their ranges; degenerate geometry is rejected.
Coordinates have origin top-left and the positive 2D determinant is
defined as left. RGB values are normalized SDR. Aspect fit is preserved
with opaque black margins. The generated source has adjustable boundary
softness, color spread and curve ink.

The document uses exactly three top-level keys: version, aspect and curves.
Version must be the integer 1. Aspect is restricted to [1/16, 16].
Each curve uses exactly points, left and right. Coordinates and RGB
components are finite normalized values in [0, 1].

The harmonic rasterizer samples each cubic using its control-polygon
length, offsets the two ramps by 0.8 grid pixels along opposite normals,
and assigns overlapping pixels to the closest sample center. Exact
distance ties retain the first encountered sample. Out-of-canvas samples
are discarded, not clamped across the outer wall.

The tracer detects edges in each smoothed RGB channel, traces contours,
simplifies them and ranks line spans by length. The initial curves are
straight cubics with colors sampled on opposite normals; their handles
can be edited to introduce curvature. Samples at one-quarter and
three-quarters of each span estimate the endpoint color ramp. This is
not optimal spline fitting, semantic segmentation, or a pixel-perfect
vectorization. The renderer approximates each cubic with eight segments
and uses inverse-distance blending of the two-sided color ramps.
It is an analytic reconstruction, not a converged Laplace/PDE solver.

Input/output image limits: at most 4096 per axis and 4,194,304 pixels;
input file <=32 MiB, document <=128 KiB. The CPU renderer also bounds
pixel-segment work at 134,217,728 evaluations. Transparent artwork is
explicitly rejected rather than silently flattened. Images with no
sufficiently distinct color constraints produce an explicit error.
Generated GPU sources are limited to 32 curves; real-time high-resolution
throughput is not established.

## Verification

    python3 scripts/test-diffusion-curves.py
    xvfb-run -a python3 scripts/test-diffusion-curve-editor.py
    bash scripts/verify-diffusion-curves.sh /path/to/hypershader.so /path/to/data

The native import test creates a disposable data root and profile, runs
the actual CLI on a synthetic image, and loads the generated effects
through the production HyperShader source loader. It compares every
RGBA channel against the CPU renderer for traced, recolored, curved,
aspect-fitted and maximum-curve documents. The NVIDIA path uses
HS_PROBE_CURRENT_DISPLAY=1. Both software Mesa and RTX 2070 SUPER passed
all five fixtures (maximum one byte difference), and the Qt drag,
recolor, add/delete, save, reopen and export test passed in an isolated
X11 session. Seven Python tests passed. The optional CI job tests
the Python/Qt authoring layer; the native import probe is separately
runnable with a matching built module. The actual Builder dock's
click-through was not exercised in this checkpoint; the generated
effects were loaded using the native source settings in isolation.

The analytic source and numerical filter paths have separate verification
requirements. Current remaining work includes richer curve fitting,
transparent input artwork, embedded OBS curve editing and adaptive solver
grids. Isolated GPU timing is documented below; live-stream throughput
and cross-platform graphics parity are not established.

## Harmonic color reconstruction

Choose **Solve harmonic preview** in the standalone editor to solve a
discrete Laplace equation instead of using the analytic shader preview.
The solver rasterizes the two color ramps on opposite sides of each cubic
curve as fixed samples. Closest samples win overlaps deterministically;
outer canvas boundaries use zero normal flux. Matrix-free diagonally
preconditioned conjugate gradients solves all three RGB channels on the
remaining pixels. Fixed colors are not altered. The reported residual
is independently recomputed with the original discrete stencil.

The editor solves on a worker, reports iterations and residual, and can
save the solved preview PNG. Editing or replacing the document cancels
the previous solve and invalidates its export. The fast analytic preview
and native effect export remain separate from harmonic reconstruction.

For a larger offline output:

    python3 tools/diffusion_curves.py render artwork.json harmonic.png --method harmonic --width 512 --height 288

The default absolute maximum residual is 1e-7 in normalized color
units; --tolerance and --max-iterations are configurable. The solver
allows at most 262144 pixels, 1024 per axis, and 384 Mi pixel-iterations.
It explicitly fails without producing output if it cannot meet the
requested tolerance. This is a numerical solution of the discrete
rasterized constraints, not exact continuous diffusion curves.
Intersecting, very close, and subpixel curves can compete for fixed
pixels. This particular solver is an offline CPU renderer; the separate native
GPU filter below uses the same rasterized constraints. No SciPy or additional runtime dependency is required.

Tests: scripts/test-diffusion-harmonic.py checks a known linear
solution, an independent Laplacian stencil, unchanged constraints,
bilateral colors, curved geometry, aspect fit, constant color,
cancellation, CLI output and failure handling. The Qt editor tests
also exercise a solved preview, PNG export, and invalidation on edit.

## Progressive native harmonic GPU filter

Use this path for iterative numerical reconstruction inside an existing
HyperShader filter. The analytic native source exporter remains separate.

    python3 tools/diffusion_curves.py export-gpu artwork.json filter.artwork.effect --grid 48

The grid's longest axis is restricted to 16–64, with the other axis
following the document aspect and a minimum dimension of two. This
bounds numerical computation, not the display resolution.

Apply the exported effect to a HyperShader filter on an existing
opaque source. Use the Builder's managed revision workflow for external
effects. Arbitrary external shader paths remain unauthorized.

### Solver graph

All numerical passes use fixed RGBA32F textures.

| Order | Pass | Storage | Purpose |
| --- | --- | --- | --- |
| 0 | seed | Baked or transient | Fixed RGB constraints and mask |
| 1 | r1 | Transient | First red parity update |
| 2 | b1 | Transient | First black parity update |
| 3 | r2 | Transient | Second red parity update |
| 4 | state | Persistent | Second black update and next-frame state |
| 5 | residual | Transient | Maximum residual and fixed-cell count per 8x8 tile |
| 6 | convergence | Persistent 1x1 | Global maximum residual and stopped status |

The solver uses red-black successive over-relaxation with omega 1.6.
Free cells average existing cardinal neighbors; outer boundaries have
zero normal flux. Fixed cells retain their seed RGB values.

On initialization or reset, r1 starts from the seed field and the
remaining three parity passes execute. Ordinary frames execute two
complete parity sweeps. Final Draw bilinearly upsamples the result,
preserves upstream alpha and aspect-fits the artwork with black margins.
Effect Mix zero returns the dry source.

The reduction clips partial tiles to the actual grid dimensions.
The residual is the maximum absolute discrete Laplacian over free cells
and RGB components. Fixed cells do not contribute residual error.

Auto-stop Relaxation defaults to enabled. Max Residual Tolerance defaults
to 0.000002, with a range of 0.000001–0.0001. Once settled, free cells copy
their previous values rather than continuing relaxation. Reset, disabled
auto-stop and sufficiently tightened tolerance resume updates.

Diagnostics:
- 0: bilinear final reconstruction.
- 1: constraint mask.
- 2: nearest-cell reconstructed field.
- 3: absolute Laplacian residual amplified by 16.
- 4: red active / green stopped, with residual represented in blue.

This is arithmetic stopping, not host-level graph scheduling. The draw
passes still execute. The floating-point residual is not a certified
bound on continuous-solution error. It is a progressive finite-grid
solve, not a GPU implementation of the CPU conjugate-gradient algorithm.
Subpixel constraints can compete and coarse grids can lose detail.

### Choosing the constraint representation

Compact export embeds constraints in the generated effect. Adjacent
constant and affine runs are merged only across contiguous fixed cells.
Interpolated RGB must agree with every original sample within 2e-9
before GPU rounding. The smaller row-major or column-major encoding wins.

The generated effect is limited to 48 KiB as a conservative authoring
policy, not a demonstrated universal compiler limit. If compact export
exceeds the budget, explicitly choose texture export or a smaller grid.
The exporter never silently lowers the grid.

Texture export separates constraint data from executable shader code:

    python3 tools/diffusion_curves.py export-gpu-texture artwork.json artwork-bundle --grid 64

The newly created bundle contains:
- filter.harmonic.effect
- constraints.png
- README.txt

Select Image for the filter's Harmonic Constraint Atlas input and
choose constraints.png.

### Constraint atlas v1

The atlas is an opaque, eight-bit RGB PNG containing three horizontal
data planes and one marker row. For solver dimensions W by H:

| Region | Contents |
| --- | --- |
| x = 0 through W-1, y = 0 through H-1 | RGB high bytes |
| x = W through 2W-1, y = 0 through H-1 | RGB low bytes |
| x = 2W through 3W-1, y = 0 through H-1 | Binary mask, replicated to RGB |
| pixel (0,H) | Version marker RGB (68,67,1) |

Image dimensions are exactly 3W by H+1.

RGB reconstruction is (high * 256 + low) / 65535.
The binary mask uses 0 for free and 255 for fixed cells. Unconstrained
RGB values contain the mean fixed color for initialization.

Quantization error is at most 0.5/65535 per normalized RGB component
before GPU arithmetic. The format is not lossless floating-point storage.

Use integer texel access and validate logical dimensions before loading.
The marker and dimensions are format checks, not an integrity hash.
Missing, wrong-size or wrong-marker atlases return dry output. Arbitrary
malformed atlas contents have not been comprehensively qualified.

Opaque RGB avoids relying on data stored in premultiplied alpha.
Do not use lossy compressed image formats for this data.

### Editing an existing bundle

1. Edit the original JSON document in the standalone curve editor.
2. Choose Publish atlas edits, select the existing bundle and confirm.
3. In the existing OBS filter, click Reload Image for Harmonic Constraint
   Atlas.

The publisher verifies that both bundle files are regular, non-symlink
files and that the existing effect exactly matches the current generated
shader. A changed aspect, grid or incompatible exporter version requires
a new bundle.

The PNG is written to a temporary sibling file, flushed and replaced
atomically. The shader and original JSON remain unchanged.

The native decoder reloads the selected filename asynchronously.
Failed decoding retains the previous valid texture. Explicitly clearing
the channel removes it.

Unlike the immutable compact seed, the texture-backed seed and residual
are evaluated each frame. Changed constraints can wake a settled solver
without recompilation or manual reset. Reset remains available.

This workflow requires a module with the Reload Image property
introduced by commit 52dad83. It is not automatic file watching or
an embedded OBS editor.

### Native qualification

The native audit accepts these fixture names:

| Fixture | Coverage |
| --- | --- |
| linear | Known linear reconstruction |
| curved | Intersecting cubic ramps on a 64x64 grid |
| dense | 32 constant-color curves, all 4096 cells fixed |
| gradient | 32 varying-color curves at maximum grid size |
| random | Randomized curves using a smaller compact grid |
| texture | Randomized curves at 64x64 using the atlas |
| odd | 37x37 grid with partial residual tiles |

The optimized exporter at 1bfb883 passed all seven fixtures on Mesa
and RTX 2070 SUPER. The audit compares rendered output with an
independent double-precision CPU solve and checks fixed colors, masks,
reset, dry bypass, convergence status and stable settled output.

The texture fixture additionally checks missing/wrong-format inputs,
valid replacement and recovery. The later reload regression at
52dad83 checks same-filename replacement through the actual native
property button and preservation of the previous valid texture on
decode failure. The three authoring suites contained 23 passing tests
at that checkpoint.

See [Development checks](../DEVELOPMENT.md#numerical-effect-qualification)
for complete test commands.

### Historical encoding evidence

These measurements refer to the specific exporter revisions and
fixtures, not the current exact generated file size.

| Fixture | Original generated code | Improved representation |
| --- | ---: | ---: |
| Dense constant curves | 316076 bytes | 13253 bytes, compact |
| Dense gradient curves | 316076 bytes | 19180 bytes, affine |
| Randomized maximum grid | 187177 bytes | 9113 bytes, texture-backed |

The oversized dense shader compiled on Mesa but produced incorrect
output. Compression and texture-backed constraints corrected the
tested outputs. Successful compilation alone was insufficient.

The maximum-grid texture fixture had 2405 fixed and 1691 free cells.
Its rendered field and final display matched the independent CPU
reference within one byte on both tested drivers.

### Historical GPU optimization evidence

The initial convergence implementation scanned the entire grid in one
fragment. The optimized version uses 8x8-cell residual tiles followed
by a small 1x1 reduction, and performs two rather than three complete
SOR sweeps per ordinary frame.

Paired native RTX 2070 SUPER measurements compared the serial exporter
at 607c295 with the tiled exporter at 1bfb883. Twelve samples per mode;
median isolated GPU source/filter draw milliseconds:

| Output | Continuous before | Continuous after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: |
| 1920x1080 | 1.85446 | 0.25784 | 1.27774 | 0.256208 |
| 3840x2160 | 1.68243 | 0.68168 | 1.68056 | 0.67976 |

The intersecting-curve fixture required 80 additional captures instead
of 50 to reach the reference within three bytes. Default residual
tolerance remained unchanged.

These measurements exclude CPU readback from the timed samples.
They do not establish end-to-end latency, live streaming FPS,
power savings or performance on other devices.

### Open qualification boundaries

- Direct OBS Builder graphical click-through.
- Embedded curve editing and automatic atlas synchronization.
- Transparent input artwork.
- General named multipass standalone-source support.
- Scheduler-level convergence pass skipping.
- Live-stream workload performance.
- Windows and macOS graphics-backend parity.

Related references:
- [Diffusion Studio](diffusion-studio.md)
- [Native graph contract](TWO-BUFFER-GRAPH.md)
- [Named texture inputs](NATIVE-SHADER-API.md#named-texture-inputs)
- [Development checks](../DEVELOPMENT.md)
