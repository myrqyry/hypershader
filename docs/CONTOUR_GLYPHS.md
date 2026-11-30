# Contour Glyphs

A native shader filter for deterministic color or monochrome character-like
reconstruction. The original 15-mask procedural dictionary compares nine
source samples per cell using ink coverage and spatial squared error. Structure
blends between coverage-only and directional matching, with separate cell
width/height, contrast, color, and amount controls. The right/bottom partial
cells are bounded and source alpha is retained. Zero amount is an exact bypass.
No font or external shader assets are bundled.

Run the existing native audit with the optional filename argument:
`scripts/verify-shipped-shaders.sh <headless-module> "$PWD/data" filter.contour_glyphs.effect`.
The isolated libobs run passed zero bypass, spatial change, active output, and
the full 38-shader catalog. The probe used an existing headless Linux module,
not a new cross-platform release build. No throughput claim: this is a
single-pass per-output-pixel procedural match, not a low-resolution atlas pass.
