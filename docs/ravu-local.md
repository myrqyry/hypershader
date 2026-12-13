# Optional local RAVU-Zoom RGB

The native filter **HyperShader: Local RAVU-Zoom (RGB)** provides 1.25–2x
SDR scaling, with a reconstruction mix. It uses the actual RAVU-Zoom-AR
RGB r3 algorithm when prepared local assets are available. Without them
it is a bilinear scaler. Inputs above 1920x1080 or outside the supported
sRGB color space bypass at their original dimensions. Zero mix keeps
the selected output dimensions. Partially covered samples fall back
to explicit bilinear color and coverage.

## Local preparation (not redistribution)

The upstream reference is [bjin/mpv-prescalers](https://github.com/bjin/mpv-prescalers)
commit `b3f0a59d68f33b7162051ea5970a5169558f0ea2`, file
`ravu-zoom-ar-r3-rgb.hook`, SHA-256
`3262afa5a27ff7ee7c95c34f86ffeea69de8526c70de593bcb8d4bb09e0e919f`.
The upstream shader header specifies LGPL-3.0-or-later.
No upstream shader, generated derivative or learned LUT is included in
the release tree. Review licensing before considering any combined
redistribution; this adapter does not change the project's license.

Download the exact pinned upstream file separately. From the repository:

    python3 scripts/import-ravu-local.py /path/to/ravu-zoom-ar-r3-rgb.hook /path/to/new/ravu-zoom-rgb

The importer refuses any other digest or an existing destination.
It retains the original source and license header, adapts only this
hook, and converts the float32 upload payloads into two little-endian
RGBA16F textures (45x2592 and 18x2592). Do not put the generated files
under the project's data or release directories.

To use a rebuilt plugin, place the prepared directory under its OBS
module configuration directory (on a conventional Linux profile,
`~/.config/obs-studio/plugin_config/hypershader/ravu-zoom-rgb`).
Add or recreate the filter after preparation. Files are read and the
shader compiled at source creation, not in per-frame rendering.
The filter uses the existing OBS filter capture path; no CPU image
readback, model runtime or per-frame file I/O.

## Qualification

    python3 scripts/test-ravu-import.py /path/to/original.hook
    bash scripts/verify-ravu-local.sh MODULE DATA LOCAL_ASSETS

Omit LOCAL_ASSETS to test the default no-assets bilinear behavior.
The ordinary catalog CI uses that test and the importer rejection
test; it does not download the upstream shader. To compare actual
readback against the original GLSL, set HS_RAVU_EVIDENCE to a new
directory when running the native probe, then build/run the independent
OpenGL reference with epoxy and EGL:

    c++ -std=c++17 -O2 scripts/verify-ravu-reference.cpp -o /tmp/ravu-reference $(pkg-config --cflags --libs epoxy egl)
    LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a /tmp/ravu-reference LOCAL_ASSETS EVIDENCE

The optional native hardware lane uses HS_TEST_HARDWARE_GL=1 with an
existing suitable X display. For the reference, run on the same display
without forcing software GL. The fixture is opaque 128x96 RGB scaled
to 192x144. Mesa matched all 110592 components exactly, and the
RTX 2070 SUPER differed by at most one code value. Additional native
checks cover 1.25x and 1.5x dry scaling, 2x dimensions, missing assets,
constant color, translucent passthrough and nontrivial reconstruction.
These tests are numerical/behavioral qualification, not subjective
image quality, HDR, cross-platform, or full-resolution throughput
qualification. The loader currently owns one pair of LUTs per filter.
