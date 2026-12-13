# Latent Studio

Six independent native HyperShader effects inspired by the supplied
Unity ShaderLab Pix2Pix architecture report. These are original
compact implementations for OBS, not direct ports of the supplied
Unity programs, and require no weights or external textures.

| Effect | Role | Parameters |
| --- | --- | ---: |
| U-Net Mosaic Cascade | Source | 12 |
| Bottleneck Manifold Lens | Source | 11 |
| PatchGAN Adversarial Lattice | Source | 9 |
| Tensor Activation and BatchNorm Field | Filter | 10 |
| U-Net Skip-Bridge Hallucinator | Filter | 10 |
| PatchGAN Discriminator Critic | Filter | 9 |

The mosaic presents 14 mirrored panels, analytic motifs, signed
activation colors, six stylized skip conduits and a 58-tick progress bar
with optional tick-10 highlight. It is not the exact 2048² tensor atlas.
The manifold is a projected, translucent hourglass of 14 layers and
six luminous conduits, not the original raymarched dielectric volume.
The lattice animates a local cellular field in tension with a geometric
anchor; its sigmoid is an analytic effect rather than a learned critic.

The tensor filter uses a bounded oriented 4x4 kernel and local mean
and variance normalization. The skip bridge estimates orientation
with four quadrant gradient products and uses quantized pigment
sampling, tangent smoothing, contour ink and detail preservation.
The critic maps local residual and variance to a sigmoid field with
optional image refraction and grid accents. None of these estimates
GAN authenticity or generates learned semantic image content. The
four palette domains are artistic colors rather than model identities.

All three filters return exact dry output at zero effect mix and
preserve alpha. They bypass translucent pixels conservatively.
Skip Bridge intentionally samples neighboring pixels; Critic can
resample image geometry (set Refraction Pixels to zero to disable
that displacement). This is not a face-local beauty collection.

## Starting values

These are manual starting points using native property names; not
bundled preset files or the Unity report's exact preset values.

| Filter | Subtle | Signature | Experimental |
| --- | --- | --- | --- |
| BatchNorm | mix .35, gain .8, norm .3 | mix 1, gain 1.6, norm .8 | mix 1, gain 3.5, norm 1 |
| Skip Bridge | mix .45, palette .25, block 1.5, ink .35 | defaults | block 6, palette .9, ink 1.25 |
| Critic | mix .4, refraction 0, grid .1 | defaults | gain 25, refraction 5, grid .7 |

Use the Source or Filter library according to role. The effects are
self-contained and use the normal native parameter metadata. No
Unity runtime is required.

## Verification

    bash scripts/verify-shipped-shaders.sh /path/to/hypershader.so /path/to/data --latent
    bash scripts/verify-latent-gpu.sh

The native loader audit passed all six compile/render contracts,
all 61 property declarations, and the three filter zero-mix and alpha
paths on the newer local HyperShader module (Mesa llvmpipe).
An older installed module also passed all six individual render rows,
but crashed during deferred-property-refresh teardown; the newer
module completed cleanly. The older shutdown issue was not repaired
as part of this shader collection.

The independent 128x96 libobs test passed all 61 control-response
checks and all three source animation checks on Mesa llvmpipe and
NVIDIA RTX 2070 SUPER. These are low-resolution synthetic pixel tests,
not full-HD or 4K throughput, visual parity to the supplied report,
or full catalog/hosted CI qualification. No 60–120 FPS claim.


Skip-Bridge's symmetric texture sampling uses an angle-free half-angle
axis and reuses the source center luminance. The 1080p comparison on
RTX 2070 SUPER measured .20275 to .19866 ms at default settings, with
four one-byte changes in an 8,294,400-byte RGBA frame. The original
one-sided Critic refraction retains its signed direction. See
[Cel Atelier's directional sampling qualification](cel-atelier.md#stable-directional-sampling-axes).
