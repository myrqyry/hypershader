# Tessera — Spatial Instruments

Original native HyperShader effects inspired by spatial conditioning and
motion-aware shading, without a diffusion model or an external render daemon.
The collection is installed with the regular shader assets. It consumes
compatible Live Latent Lab Sight publications; HyperShader does not run depth
inference itself.

## Start with depth

Add **lll.sight Depth Camera** upstream of HyperShader on the same video source.
Select a compatible model, and use its original-video output rather than a
visible depth-map preview. In HyperShader select **Tessera** in Category, choose
an effect, enable **Use Sight shared snapshots**, and choose the appropriate
channel. Check depth freshness and set Effect Mix conservatively.

| Effect | Main controls | Behavior |
|---|---|---|
| Depth Dolly | Dolly, Anchor Depth, Depth Boundary Tolerance | Signed depth-weighted radial zoom about frame center. |
| Parallax Orbit | Orbit Amount, Arc Angle, Anchor Depth | Signed lateral displacement, weighted by inverse depth and aspect ratio. |
| Spatial Puppet | Offset, Rotation, Scale, Pivot | Inverse transform inside the subject matte. Requires both depth and matte. |
| Chromatic Geometry | Effect Mix | Red = screen X, green = screen Y, blue = normalized relative inverse depth. |
| Depth Fracture | Fragment Size, Scatter, Pattern Seed | Deterministic cell displacements with depth-aware boundary protection. |
| Depth Stipple | Dot Spacing, Point Size | Grid-sampled video colors; closer depth increases apparent dot size. |
| Spatial Dissolve | Fragment Size, Dissolve Progress, Pattern Seed | Depth-weighted cells fade to transparent; place a second scene/source underneath. |
| Tracking Ink | Ink Density, Tracking Strength, Memory Half-Life | Motion/edge-sensitive ink with fading advected coverage. |
| Surface Memory | Tracking Strength, Memory Half-Life | Decaying temporal color blend, following measured motion. |
| Geometry Trails | Tracking Strength, Memory Half-Life | Bright color history with decay and depth rejection. |

Spatial Puppet also needs a compatible Subject Cutout matte. The mask is a
constraint, not an isolated object mesh; the effect moves interior texture and
does not reconstruct newly exposed background or shift the entire silhouette.

## History instruments

For Tracking Ink, Surface Memory and Geometry Trails, also add Sight Spatial
Motion upstream, and enable the appropriate shared-snapshot route. Use a
compatible producer on the same source. These filters allocate two full-size
persistent graph buffers plus their previous-frame counterparts. One contains
depth and validity, the other contains ink or color history. The first frame
starts a new history; subsequent renders only apply displacement when a new
flow sequence is present. History fades by seconds, and current/previous depth,
path discontinuities, flow coverage, low confidence and contradictory certified
content reject unsafe reuse. The three effects return the original frame when
required signals are missing. Enable Clear History, then disable it to start
fresh; Effect Mix zero also clears history.

## Practical limits

- Relative inverse depth is not a calibrated metric camera pose. Dolly, orbit,
  fracture and puppet are bounded screen-space warps; they cannot see behind
  objects. Depth Stipple is a point-cloud look, not 3D point splatting.
- Depth boundaries and alpha mismatches are rejected conservatively. Spatial
  Dissolve intentionally reduces premultiplied RGB and alpha together; the
  other filters preserve source alpha. Use SDR video for the qualified path.
- Motion history is creative temporal feedback, not a verified long-term
  3D surface tracker. Missing or stale signals fail dry, not through invented
  geometry. Full independent object choreography and genuine 3D accumulation
  require a different geometry substrate.
- Effects have bounded per-pixel sampling; the history filters need additional
  memory and GPU passes. No frame-rate guarantee, live production acceptance,
  HDR, Windows or macOS runtime certification is implied.

## Development

Generated standalone effects are in `data/shaders/root/tessera`.
Edit `scripts/generate-tessera.py`, regenerate and run
`python3 scripts/generate-tessera.py --check`.
`scripts/verify-tessera.sh` draws actual libobs techniques with controlled
depth, matte, alpha and flow textures. It verifies dry fallback, effect
response, boundary protection, depth rejection, clear/first-frame behavior,
content conflict, low coverage and one-step motion versus repeated rendering.
The native shipped-catalog audit checks all ten real preset-loader contracts.
Release staging pins the exact generated assets.

## Local verification record (2026-12-12)

All ten compiled and drew actual pixels in the deterministic native probe.
The shipped-catalog audit passed all 82 effects on the existing Linux OBS
module; the native Tessera category and selected path passed the focused
property-picker probe. The full legacy picker test expects upstream Shabon/
Rikiya collections that are absent in this curated asset tree; its existing
assertions remain unchanged.

An opt-in real Sight/HyperShader integration test is available:

```sh
scripts/verify-tessera-live.sh SIGHT_MODULE SIGHT_DATA HYPER_MODULE HYPER_DATA DEPTH_MODEL
```

Using the existing local Depth Anything V2 Small ONNX and Spatial Motion
producer, six depth effects changed actual rendered pixels, three history
effects changed moving video with available depth and flow, and all returned
to dry video when shared snapshots were disabled. Spatial Puppet was tested
with controlled matte pixels and actual missing-matte fallback; real cutout
model activation remains unqualified. These tests used isolated libobs/Mesa,
not live OBS, a hardware performance measurement, or a full new binary build.
