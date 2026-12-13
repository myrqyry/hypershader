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

Remaining: richer curve fitting, persistent curve document loading in
OBS, native real-time constrained PDE reconstruction for editable geometry,
transparent artwork, and full-resolution benchmarking. The offline
harmonic solver described below is available now.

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
pixels. It is an offline CPU renderer, not a native real-time PDE
shader. No SciPy or additional runtime dependency is required.

Tests: scripts/test-diffusion-harmonic.py checks a known linear
solution, an independent Laplacian stencil, unchanged constraints,
bilateral colors, curved geometry, aspect fit, constant color,
cancellation, CLI output and failure handling. The Qt editor tests
also exercise a solved preview, PNG export, and invalidation on edit.
