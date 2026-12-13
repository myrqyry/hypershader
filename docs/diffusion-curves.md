# Editable diffusion curves

An optional local authoring tool for Diffusion Studio. No cloud, API keys,
models or new native OBS dependencies. It creates editable cubic curves
from opaque raster artwork and exports a self-contained native source.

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
Keep the JSON to edit/re-export; output files are exclusively created,
not overwritten.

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

Remaining: richer curve fitting, direct live curve-document editing in
OBS, transparent artwork, adaptive solver grids and full-resolution
benchmarking. Both offline harmonic rendering and native progressive GPU
filter export are available below.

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

The editor's **Export compact GPU filter** button and CLI command:

    python3 tools/diffusion_curves.py export-gpu artwork.json filter.artwork.effect --grid 48

compile the document's two-sided rasterized constraints into one
self-contained effect. Choose a longest grid axis from 16 to 64; the
other axis follows the document aspect (minimum 2). This is the solver
grid, not an output resolution cap. Apply the exported effect via
HyperShader Builder to a HyperShader **filter** on an existing opaque
source (such as a Color Source), not to a HyperShader source instance.
No live scene is changed by export. Keep the JSON for future edits and
export a new revision after changing the geometry.

The current seven named passes use fixed RGBA32F textures, including tiled residual reduction and a 1x1 convergence status pass. The baked seed pass
contains immutable Dirichlet RGB samples and their mask, generated by
the CPU rasterizer. Four successive red/black parity updates perform
two SOR sweeps per graph frame, with omega 1.6. Free cells average only
existing cardinal neighbors (zero normal flux); fixed cells return their
original RGB in every sweep. The final persistent state is read the next
frame. Intermediate transient targets can be reused by the existing
planner. A reset starts from the mean fixed color and runs the remaining
three parity steps; holding reset produces the same starting field each
frame. The Draw pass bilinearly upsamples the field, preserves the
upstream alpha, and aspect-fits against black margins. Effect Mix zero
returns the dry source. Diagnostics 1/2/3 expose the seed mask,
nearest-cell solution, and absolute Laplacian residual amplified 16x
and clamped to display range. Diagnostic 4 shows automatic-stop status.

This is a progressive finite-grid solve in the actual OBS GPU filter
graph, not a GPU implementation of the CPU conjugate-gradient algorithm.
Current exports evaluate the maximum absolute discrete residual on the GPU
and can stop relaxation updates when it falls below the configured
tolerance. The displayed diagnostic is quantized, not a certified error
bound on the continuous solution.
Subpixel constraints can compete, and coarse grids can lose detail.
The native source graph remains unchanged. There is no direct live
curve editor inside OBS, and no full-size performance guarantee.

Qualification: scripts/verify-diffusion-gpu.sh MODULE DATA uses a
disposable module data root/profile, a 32x16 constraint grid with two
colored vertical curves, and 128x64 output. On Mesa llvmpipe and RTX
2070 SUPER the graph converged within the 110-capture test window to
the byte-quantized independent CPU field; all sampled bytes matched in
both the nearest-cell diagnostic and bilinear final display. The
constraint mask, fixed colors, reset and dry bypass matched exactly.
The amplified residual displayed zero (not proof of zero float error).
The existing Python and Qt tests cover deterministic export, valid
grid limits, no overwrite, and editor export. The native GPU test is
runnable separately with a matching libobs module. Windows/macOS,
the Builder click-through and arbitrary geometry are not fully qualified;
see the later maximum-grid, texture and timing results. See the additional maximum-grid
qualification below.


### Maximum-grid qualification

The exporter now groups adjacent identical constraint runs and repeated
rows (or columns, whichever encoding is shorter). Equality compares the
same nine-decimal RGB literals used by the original encoder, so no
additional color quantization is introduced.

The native audit accepts a third argument: linear (default), curved, or
dense. The curved fixture uses two intersecting cubic curves with
different endpoint color ramps, a 64x64 grid and square artwork fitted
into the 128x64 output. The dense fixture uses all 32 curves and 4096
fixed cells with constant bilateral colors. On the installed Linux
module, Mesa and RTX 2070 SUPER both passed all three cases. The curved
field reached <=3 byte maximum error in 50 additional captures after
the four early captures, final display <=2 bytes, fixed colors <=1,
and exact mask, reset and dry bypass. The dense shader previously
generated 316076 bytes and produced incorrect output despite reporting
successful compilation on Mesa. The compact version generates 13253
bytes and matches the CPU reference exactly on Mesa and within one byte
on NVIDIA. These are captured-output tests, not GPU frame-time or
arbitrary dense gradient qualification; documents with many distinct
rasterized colors may still generate large shaders. The early-stop
criterion is an independent CPU reference comparison in the test
harness, separate from the automatic convergence stop in current exports.

    bash scripts/verify-diffusion-gpu.sh MODULE DATA curved
    bash scripts/verify-diffusion-gpu.sh MODULE DATA dense


### Dense gradient constraints

The exporter also merges affine color runs when interpolation of the
nine-decimal endpoint literals agrees with every original raster sample
within 2e-9 in normalized RGB before GPU floating-point rounding.
Mask gaps are never merged. The shorter row-major or column-major
encoding is used.

The 32-curve gradient fixture has all 4096 fixed cells at 64x64.
The old encoder generated 316076 bytes, compiled on Mesa, but returned
incorrect output (maximum field error 142 bytes and mask error 255).
The affine encoder generates 19180 bytes. The installed module's
native audit matches the CPU field exactly on Mesa and within one byte
on RTX 2070 SUPER, including the fixed colors and final output.
The original linear, intersecting-curve and dense constant-color cases
continue to pass on both drivers.

An intentionally conservative 48 KiB generated-effect budget rejects
overly complex constraints before an effect is written. This is an
authoring policy, not a measured hard limit of either driver. The
deterministic 32-random-curve fixture exceeds this budget at 64x64
(187177 bytes without the guard), but exports at 16x16 (25952 bytes).
The smaller grid passes the native comparison on both drivers, exactly
on Mesa and within one byte on NVIDIA. The user must explicitly choose
a smaller grid or simplify the curves; the exporter does not silently
reduce resolution. The texture-backed export described below removes that shader-size constraint.

    bash scripts/verify-diffusion-gpu.sh MODULE DATA gradient
    bash scripts/verify-diffusion-gpu.sh MODULE DATA random

The Python and Qt regression suites now contain 21 tests. No change to
the OBS module binary or filter graph runtime is required. Existing
exports are not modified automatically. See the later convergence and timing qualification.


### Texture-backed constraint export (complex artwork)

Choose **Export GPU texture bundle** in the local curve editor or run:

    python3 tools/diffusion_curves.py export-gpu-texture artwork.json artwork-bundle --grid 64

This creates a new directory containing filter.harmonic.effect,
constraints.png and setup instructions. The compact single-file export
remains available. Apply the effect to a HyperShader filter, select
Image for the **Harmonic Constraint Atlas** input, and select the
exported constraints.png. Keep both files. Toggle Reset Field on and
off after replacing the atlas. The exported image is data, not a
displayable artwork or an ordinary color texture.

The opaque RGB PNG stores the high and low bytes of each 16-bit
normalized RGB component in two horizontal planes and the binary
constraint mask in a third plane. Unconstrained RGB samples contain
the mean fixed color, used for initialization. A version marker occupies
the final row. The native shader checks the expected dimensions and
marker before displaying any reconstruction; missing/wrong-size or
wrong-marker textures give exact dry output. This is a format check,
not an integrity hash. As with other HyperShader image inputs, an
unsuccessful asynchronous file replacement can retain the previous
valid image; explicitly clearing the channel removes it.

The seed is refreshed each graph frame so the existing image-channel
loader can supply a newly selected atlas. Current exports use seven passes and RGBA32F persistent history. Constraint encoding introduces
at most 0.5/65535 normalized RGB error before GPU arithmetic (not
lossless float precision). Texture size and shader complexity depend
on grid size rather than curve density. The grid is still limited to
16–64 on its longest axis. No new native module or image decoder is
required.

The installed module on Linux passed the previously oversized
32-random-curve fixture at 64x64, with 2405 fixed and 1691 free cells.
The texture-backed shader is 9113 bytes versus 187177 bytes for the
unguarded compact export. Both Mesa and RTX 2070 SUPER reached <=1
byte maximum field and display error versus the independent
double-precision CPU solve, with exact masks, reset, bypass, missing
input, wrong-marker, wrong-size and valid-input recovery. Fixed cells
matched within one byte. The authoring tests check every encoded
constraint's quantization, bundle contents, exclusive destination
creation, CLI and Qt editor export. The actual Builder dock
click-through, arbitrary malformed atlases and non-Linux backends remain
unqualified. See the later convergence and timing results.

    bash scripts/verify-diffusion-gpu.sh MODULE DATA texture


### Automatic convergence and isolated GPU timing

The initial automatic-stop implementation added an eighth, persistent 1x1
RGBA32F pass. It scans the final field and evaluates the maximum
absolute discrete Laplacian residual across all free cells and RGB
components, excluding fixed cells. The default **Auto-stop Relaxation**
is on, with **Max Residual Tolerance** default 0.000002 (range
0.000001–0.0001 in normalized color units). The following frame copies
settled free-cell values rather than continuing SOR; fixed constraints
are still applied. Reset and disabling auto-stop override the stopped
state. Tightening tolerance below the recorded residual resumes updates.
Diagnostic 4 displays red for active and green for stopped, with blue
proportional to the measured residual (scaled and clamped).

The compact seed is immutable, so settled residuals can be reused.
Texture-backed constraints can change asynchronously: the reduction
rechecks them every frame, allowing a changed valid atlas to wake the
solver without a manual reset. No CPU readback is needed by the filter.
A reset remains available for deterministic reinitialization. GPU
floating-point residuals are not certified bounds on solution error.
The existing dispatches still run: this is an arithmetic stop, not
a host-level pass scheduler or power-saving guarantee.

Native regressions on the installed Linux module: six cases passed on
both Mesa and RTX 2070 SUPER (linear, curved, dense, gradient, random,
texture). Each checked stopped status, stable output, CPU reference
agreement, disabling/re-enabling stopping and reset. The texture case
also replaced a valid atlas while stopped with inverted color data,
without reset, and verified reconvergence to the independent reference.

The isolated timing harness measures GPU timestamps around the actual
native source/filter draw, excluding CPU readback from timed samples,
with a 64x64 solver grid and 32 randomized curves. On RTX 2070 SUPER,
12 samples per mode, interleaved groups, median milliseconds:

| Output | Source only | Continuous relaxation | Settled |
| --- | ---: | ---: | ---: |
| 1920x1080 | 0.025 | 1.502 | 1.574 |
| 3840x2160 | 0.092 | 1.681 | 1.880 |

Both filtered modes rendered below 2 ms median in this fixture, but
settling did not improve measured GPU time. The texture reduction still
runs and can dominate the small solver. These are isolated draw
measurements, not live streaming FPS, end-to-end latency or a guarantee
for arbitrary content. Other OBS scene workloads and drivers may vary.

    HS_PROBE_CURRENT_DISPLAY=1 HS_HARMONIC_BENCH_SIZE=1080p bash scripts/verify-diffusion-gpu.sh MODULE DATA texture
    HS_PROBE_CURRENT_DISPLAY=1 HS_HARMONIC_BENCH_SIZE=2160p bash scripts/verify-diffusion-gpu.sh MODULE DATA texture

Previous exports remain usable; regenerate to opt into the
new behavior. The installed module does not need rebuilding.


### Parallel residual reduction

The newer exporter replaces the serial full-grid scan with 8x8-cell
tiles, followed by a small 1x1 maximum/count reduction. Partial edge
tiles skip out-of-range cells, and the reduction preserves the same
maximum absolute free-cell residual and fixed-cell count. The graph
uses four parity passes (two SOR sweeps), rather than six, to stay
within the existing pass budget. The seed and final state are retained
through their last consumers. No shared scheduler or CPU readback
changes are needed. Settled arithmetic still executes graph draws;
the optimization reduces the cost of those draws rather than skipping
them entirely.

On the installed Linux module, all seven cases (linear, curved, dense,
gradient, random, texture, and the new odd 37x37 grid) passed on Mesa
and NVIDIA, including convergence status, frozen output, reset, dry
bypass, and changed atlas recovery. The 64x64 intersecting-curve
fixture now reaches the reference within three bytes after 80
additional captures, versus 50 for the six-parity-pass version.
The default tolerance is unchanged. All 22 Python/Qt tests passed.

Paired native benchmarks on RTX 2070 SUPER with the same fixture,
module, and 12 samples per mode, comparing the exporter at 607c295
with the tiled exporter (median GPU draw milliseconds):

| Output | Continuous before | Continuous after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: |
| 1920x1080 | 1.85446 | 0.25784 | 1.27774 | 0.256208 |
| 3840x2160 | 1.68243 | 0.68168 | 1.68056 | 0.67976 |

These are isolated source/filter draw timings, not streaming FPS.
The earlier serial reduction had more variable sample timings.
Regenerate effects to use the new graph; old exports remain usable.
Actual host-level skipping, direct editing inside OBS, transparent
artwork and live-stream performance are not implemented or qualified.

### Updating artwork without rebuilding the shader

Export a texture bundle once and apply its effect and constraints.png
to a HyperShader filter. After editing the document, click **Publish
atlas edits** in the standalone editor, select that existing bundle,
and confirm replacement. The editor verifies that the bundle shader
matches the current aspect, solver grid and exporter version. It
atomically replaces only constraints.png; the shader and original
JSON remain unchanged. For changed aspect/grid or an older incompatible
export, create a new bundle instead.

In the filter's **Inputs → Harmonic Constraint Atlas** image input,
click **Reload Image**. The existing worker decodes the currently
selected path asynchronously and retains the last valid texture on
decode failure. The native solver wakes and converges to the changed
constraints without recompilation. Reset remains available if desired.
The reload button also works for other selected HyperShader image
inputs. No polling, automatic file watching, CPU readback or new
render-thread file I/O is introduced.

Verified with a freshly built Qt-enabled Linux module: the native
texture test replaces the same selected PNG while settled, clicks the
real property button, compares the result with the independent CPU
field, then attempts to reload an invalid image and checks retention
of the previous valid output. Mesa and RTX 2070 SUPER both pass.
The authoring tests verify atomic publication, unchanged shader,
incompatible-bundle rejection and the editor action. This is a
two-click authoring workflow, not an embedded OBS curve editor or
automatic live synchronization. The reload property requires the new
module build. Existing seven-pass texture bundles from the same
exporter are compatible.
