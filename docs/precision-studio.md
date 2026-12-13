# Precision Studio

Select **Source / Precision - Mandelbrot Explorer** in a HyperShader
source. Start in the default fast float mode for ordinary framing.
Choose the exact 70-bit fractional arithmetic mode for deep zooms
and choose a center preset (Seahorse Valley, Left tip, Main cusp).
Zoom exponent 0–50 sets the vertical viewport span to 2^-n; the
horizontal span accounts for aspect ratio. Local pan offsets are
relative to the current viewport. Escape-count grayscale is a
diagnostic view; the palette view adds color.

## Exact camera words

The custom center uses four unsigned 20-bit words per coordinate,
least significant first, representing a signed two's-complement
80-bit integer scaled by 2^-70. The shader combines them without
converting the center into a single float. Convert decimal coordinates
locally (no dependencies beyond Python):

    python3 scripts/precision-center.py -- -0.743643887037151 0.131825904205330

Enter the reported X and Y words in the corresponding fields after
choosing Custom exact words. The converter truncates toward zero and
accepts centers in [-4,4]. The local per-pixel offsets still begin as
float32 values, but are scaled separately and added in fixed point.
The three built-in centers are not promises of detail at every zoom;
adjust coordinates and iterations to explore.

## Reusable library

Include data/stdlib/precision.glsl. This is an original bounded
implementation inspired by Rohan Fredriksson's MIT-licensed
[GLSL Arbitrary Precision Arithmetic](https://github.com/RohanFredriksson/glsl-arbitrary-precision).
No upstream implementation code is copied. Unlike configurable
arbitrary precision, this format is fixed: eight base-1024 digits,
70 fractional bits, signed range [-512,512). Add/subtract and multiply
wrap modulo 2^80; multiplication truncates toward zero. Digit products
and convolution sums remain exactly representable in float32. Use
hs_fixed_words or hs_fixed_make for exact input; hs_fixed_from_float
is only for already bounded local float values. Conversion back to
float discards low bits. Signed comparison operates on the digits.
Fractal processing is bounded to 16–128 iterations and valid centers.

Deep mode is deliberately opt-in and can be expensive: each escape
iteration performs several multiword operations per pixel. Start at
a low source resolution (e.g. 320x240), and use fast float mode for
ordinary zoom levels. At extreme zoom the fast mode cannot resolve
adjacent points. No live frame-rate guarantee, adaptive render budget,
arbitrary precision level, Julia source, or Graph Studio nodes are
implemented here. The 50-bit zoom limit leaves room for pixel offsets
within the 70-bit fractional representation; it is not a universal
guarantee of numerically accurate escape classification.

## Qualification

The native libobs fixture exercises 32 deterministic independently
generated Python integer cases (signed add/subtract/multiply,
carry/borrow, wrap, comparison, exact word reconstruction). The
Mandelbrot source is checked at span 2^-48 around the left tip, with
30 sampled pixels for each of the preset and a custom center shifted
by 2^19 fixed-point units. Mesa llvmpipe and RTX 2070 SUPER OpenGL
pass the arithmetic and both deep-source checks. The test fixtures
render 240x136 pixels; this is correctness evidence, not a throughput
benchmark or cross-platform qualification.
