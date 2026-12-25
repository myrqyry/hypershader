# Optical Halation (native hypershader filter)

`root/optical_halation.effect` diffuses actual bright pixels into localized
warm halos and directional aperture glints, inspired by optical diffusion
and film halation rather than procedural flare overlays. It uses 13 Karis-weighted bright taps at each of
two scales (26 samples per source pixel), a continuous luminance soft knee,
and a warm extended fringe. Diffraction uses 2–16 weighted tap pairs along each of two, three, or
four axes, scaling tap count with ray length to limit repeated highlights.
The default six-ray 12-pixel aperture uses 54 additional samples, and
the longest eight-ray aperture is bounded at 128 additional samples;
strength zero skips this gather entirely. Thresholding uses straight highlight color and
weights the emission by captured coverage. The source alpha remains
untouched; glints respond to source pixels, never artificial flare sprites. It is a **single-pass approximation**, not a true multilevel
downsample/upsample bloom pyramid.

Add hypershader to a video source and choose **Optical Halation** from
the shader picker. The controls are:

- **Bloom Intensity:** 0 bypasses the effect; 0.85 is the starting point
- **Luma Threshold / Soft Knee:** define which source highlights spread
- **Bloom Radius / Halo Spread:** determine local and wide glow footprint
- **Halation Warmth:** adds red-orange spectral emphasis to the wide halo
- **Diffraction Strength:** 0 skips the directional gather; 0.3 is the
  starting point. Bloom Intensity controls the entire effect.
- **Diffraction Rays:** choose 4, 6, or 8 aperture rays.
- **Ray Length (px) / Ray Rotation (deg):** set reach and orientation in
  output-pixel coordinates, independently of aspect ratio.

For a restrained natural-camera look, start with the defaults, lower
Intensity if whites become too hot, and raise Luma Threshold to restrict
the bloom to practical light sources. No synthetic chromatic channel split
or random noise is used.

## Real verification

```bash
scripts/verify-optical-halation-gpu.sh
scripts/verify-optical-halation-filter.sh
```

The first test compiles the real effect using libobs/OpenGL and verifies
bright-pixel spread, warm fringe, no effect when disabled or when no
highlight meets the threshold, unmodified alpha, rotated directional
response and emission from partially covered highlights. It also draws
the procedural Lookdev bokeh field at fixed times, changes the aperture
profile, rotation, glass and diffraction settings, and seeks back to an
identical rendered frame.

The second runs the **actual hypershader plugin** in a disposable
libobs video graph with moving high-contrast video, verifies the async
shader loader, native diffraction menu and grouped scalar controls, and compares actual rendered
pixels with the input at nonzero and zero intensity. It uses the source
repository as the isolated plugin's data root so the plugin's existing
shader path security checks remain intact. It never changes the user's
installed plugin, OBS scenes, or filter settings.

Neither test establishes real-camera appearance, hardware cost at
1920x1080, HDR correctness, or interaction with every existing filter.
The default GPU route uses Mesa/llvmpipe in an isolated Xvfb session.
For a physical GPU on an existing X display run
`HS_TEST_HARDWARE_GL=1 scripts/verify-optical-halation-gpu.sh` and check
the adapter line. These tests do not establish streaming throughput.

## Catalog stills

Run `scripts/render-optical-previews.sh MODULE DATA` to capture actual
native SDR frames for Optical Halation, Lookdev Exponential Splat Bokeh
and Incandescent Bauble Halation. The filters use a synthetic arrangement
of point lights on a dark surround, with stronger preview intensity;
the source uses its ordinary defaults. The PNG names use the current
effect-file SHA-256, and published assets are pinned by Git blob identity
in `scripts/release-assets.txt`. Preview stills demonstrate shader output,
not scene-independent appearance or frame-rate qualification.
