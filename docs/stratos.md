# Stratos — atmospheric scattering and optical strata

Six independent native effects inspired by the supplied glsl-atmosphere
Shadertoy translation report (four flagship designs and two blueprints).
Search **Stratos -** in the shader picker. These complement the Aurelia
collection rather than replacing its existing sources. No upstream
source files, textures, external runtime or atmospheric LUT is imported.

| Effect | Role | Mechanism |
| --- | --- | --- |
| Orbital Limb and Terminator Caustics | Source | Rescaled planet and atmosphere spheres, 16 primary × 6 secondary transport samples, procedural clouds, stars and airglow |
| Phase-Space Scattering Interferometer | Source | Five analytic optical shells, Rayleigh/Mie phase contours and 16 × 8 drafting fringes |
| Baroclinic Gravity-Wave Plume | Source | Dual exponential scale heights, procedural curl displacement and directional backlighting |
| Beer-Lambert Crepuscular Mie Transport | Filter | Linear-luminance optical depth, four cardinal gradient samples and twelve directional highlight taps |
| Phase-Tensor Horizon Dichroism | Filter | Four-quadrant tensor and signed Scharr gradient from nine samples, six tangent taps and spectral attenuation |
| Laminar Quadrature Altimeter | Filter | Five-tap bilateral luminance smoothing, adaptive lattice sample, 16-stratum optical-depth mapping and eight secondary contours |

## Starting values

The native defaults preserve the report's flagship parameter values.
All 43 scalar controls are editable; the two blueprint implementations
use selected defaults and practical bounded ranges.

- Orbital limb: intensity 24, exposure 1.15, Mie g 0.78, Rayleigh
  and Mie density 1, pendulum speed 0.22, cloud cover 0.56, airglow 0.38.
- Interferometer: Mie g 0.74, breath 0.14, optical density 1.15,
  drift 0.28, quadrature ink 0.72, caustic gain 1.35, exposure 1.1.
- Plume: height ratio 6.67, shear 0.65, solar pendulum 0.3,
  aerosol density 1.2, exposure 1.15.
- Crepuscular: mix 1, angle 0.82, swing 0.28, speed 0.35,
  length 0.22, threshold 0.42, gain 1.15, depth 1.25, Mie g 0.758.
- Phase tensor: mix 1, angle 0.65, speed 0.25, relief 4.2,
  Mie g 0.76, spread 2.6, depth 1.35, gain 1.1.
- Altimeter: mix 1, strata 16, sub-contours 8, lattice 128,
  depth 1.25, magenta sentinel accent 0.15.

Reduce filter mix, optical depth and gain for subtle footage grading.
Set pendulum speed to zero to lock the base light direction. The two
most expensive sources use bounded loops; high-resolution performance
has not been measured.

## Native choices and limitations

The orbital source uses projected midpoint sphere intersection with
positive entry distances, clamps integration to the near ground hit,
and gates secondary illumination by the solar ray's nearest approach.
Density never grows exponentially below ground. Rayleigh/Mie scale
heights preserve the 6.67 ratio; the spectrum and scene scale are
artistic, not calibrated Earth radiance. Surface clouds use a compact
angular noise approximation rather than the report's full 3D FBM.
The analytic glass uses explicit pixel-size antialiasing. The plume is
a procedural warped density field, not a fluid solver.

Video effects interpret luminance as a proxy for optical thickness,
not measured depth, visibility or true physical shadow transport.
The phase tensor uses four distinct quadrant gradients rather than
a single rank-one outer product. All filters preserve coverage and
leave translucent source pixels unprocessed; zero mix is exact dry
bypass. The altimeter intentionally resamples low-gradient regions.
No real depth map, reconstruction or geometric scene tracking.
The supplied report's frame-rate estimates are not independently
established, and HDR and photometric accuracy are not qualified.

## Native verification

    scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data --stratos

The isolated 160x96 libobs test checks six compile/render and role
contracts, all 43 control properties, opaque output, and three
exact zero-mix/alpha-preservation paths. The preimplementation test
found no Stratos effects and failed. The new six-effect native
regression passed on Mesa software OpenGL.

The same six native tests passed on NVIDIA RTX 2070 SUPER OpenGL,
including all 43 parameters and the three alpha/zero-mix paths.
Local source-export, shared CI contract and README link checks passed.
Full catalog, hosted CI and high-resolution performance remain
unqualified. Evidence: isolated logs on the Windows storage volume.
