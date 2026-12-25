# Lookdev — procedural studio and image inspection

Six native single-pass hypershader effects inspired by the supplied
image-blaster shader translation. Independently implemented visual
analogies, not imported image-blaster code, actual Gaussian splat assets,
object extraction, physics, depth reconstruction or a separate runtime.
Search **Lookdev -** in the shader picker.

| Effect | Role | Controls |
| --- | --- | --- |
| Exponential Splat Bokeh Field | Source | Focal distance, sharp range, falloff rate, aperture, disk/Gaussian profile, circular/4/6/8-blade aperture and rotation, glass catchlights, splat diffraction, drift speed, rack focus, anisotropy |
| Clean-Plate Cleave and Clay Collider | Source | Cleave position/speed, lift amount, wire density/thickness, shadow opacity, orbit speed, axis guides |
| Harmonic Boids Tether Lattice | Source | Agent count, neighbor/separation radii, flutter frequency, shell opacity, tether glow |
| Anisotropic Splat Re-Projection and Exponential DoF | Filter | Mix, density, anisotropy, focal plane, sharp range, rate, aperture, kernel profile, relief |
| Uncover and Wireframe Collider Inspect | Filter | Mix, lit/clay/wire mode, mesh density/warp, relief depth, wire opacity, sweep speed, split position, guide intensity |
| Kinetic Velocity-Smear and Transient Bloom | Filter | Mix, smear length, maximum pixel offset, edge gate, bloom threshold/intensity |

## Suggested looks

Defaults represent the signature look; the following values are starting
points for manual adjustment, not separate saved presets.

- Splat field: focal distance 4.2, sharp range 0.55, aperture 0.095;
  reduce aperture and rack focus for a calmer architectural field. Use a
  circular aperture for soft disks, or six blades with glass catchlights
  0.45 and splat diffraction 0.25 for faceted optical texture.
- Cleave: default animated sweep and lift; set cleave speed to zero
  for manual inspection, or lift amount to zero for grounded objects.
- Tether lattice: 16 agents, shell opacity 0.55, tether glow 0.85;
  reduce count and opacity for cleaner compositions.
- Re-projection: density 115, focal plane 0.32, aperture 0.65;
  increase density and reduce aperture/relief for a subtler treatment.
- Collider inspect: mode 0.52, density 30, warp 0.62, split 1.15;
  set mode near zero for lit wire, one for a skeletal view, and split
  near 0.5 for a before/after wipe.
- Kinetic bloom: smear length 18, maximum offset 8 px, edge gate 0.045,
  bloom threshold 0.85, intensity 0.4; reduce length and intensity for
  less pronounced dispersion and glow.

## Implementation scope

The field composites six depth strata, each with a bounded 3x3
ellipsoid gather, exponential dead-zone defocus and area-scaled
kernel weights. This is a procedural projected field, not a loaded
3DGS scene; within-layer overlap is aggregated before transmittance
compositing. Polygonal coverage follows the distance to the aperture
boundary in the rotated local ellipse. Glass catchlights combine a
narrow upper-window reflection, a grazing rim and warm floor bounce;
particles retain stable cell and stratum identities. The directional
scintillation is analytic and stays inside each aperture footprint,
so it does not bleed additively through nearer strata. Explicit time
sampling, not accumulated velocity or a frame-dependent hash, drives
the whole field. The clay diorama uses bounded signed-distance tracing,
recessed sockets, three lifted primitive objects, approximate shadow
marching, triplanar wire patterns and depth-tested axis marks.
The fluttering agents use closed-form orbits, analytic sphere shells,
small wing lobes and tethers; they are not a neighbor-simulation solver.

The video splat filter averages spatially distinct gradients for its
structure tensor and uses a brightness/edge proxy for focal distance.
It does not consume actual depth. The collider filter uses luminance
relief and local mixed-partial corner cues, not a reconstructed mesh;
a diagonal edge can also produce a corner response. The kinetic filter
uses a static spatial gradient gate, eight directional samples, chromatic
asymmetry and thresholded highlight bloom. It does not measure temporal
motion or audio transients, so strong static edges can activate it.
No audio input, previous-frame dependency or extra render pass is used.

All three video filters leave translucent pixels unprocessed to preserve
OBS alpha compositing and provide exact zero-mix bypass. Kinetic smear
and splat reconstruction intentionally resample the picture; use
Effect Mix zero for undistorted passthrough. The two costly procedural
sources have bounded loops but no measured universal frame-rate claim.
No HDR or real-world photometric fidelity claim is made.

## Native regression

    scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data --lookdev

The isolated 160x96 native libobs regression checks all six roles and
compile/render contracts, 49 native scalar controls, a native aperture-shape menu, three filter
alpha and dry-bypass paths, and the kinetic gate on smooth and hard-edge
fixtures. It requires zero changes away from the hard edge, not a
minimum whole-frame change for the intentionally selective effect.

The suite requires native OpenGL, which may be a physical GPU or software
renderer. The kinetic gate checks changed edge pixels, zero distant
pixels and exact dry output. Shipped-surface tests do not establish
universal performance or platform equivalence.


The optical sample test `scripts/verify-optical-halation-gpu.sh` draws
the bokeh field directly with a fixed clock and verifies differences
for circular/polygonal aperture, angular rotation, glass and diffraction,
as well as exact reconstruction upon seeking back to a sampled time.
