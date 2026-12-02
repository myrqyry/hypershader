# TransitionFX-inspired OBS collection

These are native hypershader **A/B scene transitions**, independently authored from the documented visual behavior of [TransitionFX](https://github.com/EmbarrassingMoment/TransitionFX_Dev) (MIT; reference tree `932074db84d3c08c01c40b0377d5cb56f6bf6889`). The [original MIT notice](../data/licenses/TransitionFX.txt) is retained. No Unreal binaries, material assets, or engine code are required or redistributed. These are OBS adaptations, not exact pixel-equivalent Unreal material conversions.

## Use in OBS

In Scene Transitions, add **hypershader Transition**, choose **Transitionfx** as the Category, and select a **TFX:** preset. Use the normal OBS duration. The two live scene textures occupy `hs_input0` and `hs_input1`; progress comes from OBS, not a wall clock. No special stinger files or other plugins are required.

- **Effect Strength / Scale** controls shape scale, feathering, or effect intensity depending on the preset.
- **Timing Bias** bends transition progress without changing the endpoints.
- **Angle** is available on Linear Wipe, Split and Radial Wipe; **Corner** on Corner Wipe.
- **Texture Mask**: select an image file in Texture Input 2. Black reveals B first, white last. With no usable texture it uses a horizontal gradient. Other presets are entirely procedural.
- **TV Switch Off** intentionally goes black at the midpoint, then opens into the incoming scene.

## Effects (33)

- Blinds
- Box
- Box Roll
- Checkerboard
- Corner Wipe
- Cross Wipe
- Diamond
- Diamond Band Wipe
- Dissolve
- Fade
- Fan
- Flower Iris
- Hexagon
- Iris
- Linear Wipe
- Orbit Rings
- Pixelate
- Polka Dots
- Radial Wipe
- Random Tiles
- Ripple Rings
- Slice
- Sliding Doors
- Spiral
- Spiral Tiles
- Split
- Stripe Cascade
- Texture Mask
- Tiles
- Triangle
- TV Switch Off
- Wavy Curtain
- Wind

## Qualification

Run `scripts/verify-transitionfx.sh /path/to/hypershader.so /path/to/data` against an installed or staged compatible module. The test uses isolated libobs/OpenGL, two distinct patterned live scenes, actual native effect compilation, manually controlled progress, rendered pixel comparisons, native settings and collection discovery. It also loads and removes an actual grayscale mask. Software OpenGL on Linux is the qualification target; this is not evidence of Windows/macOS, HDR, physical GPU frame time, or pixel parity with Unreal.
