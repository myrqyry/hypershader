# Temporal Ghosts — captured-frame afterimages

Independent technique study from [Ultra Afterimage VFX](https://www.fab.com/listings/7ebf6b8b-d0a0-4da0-b95d-3b9411101e46).
Public gallery material shows progressively fading copies behind a moving mannequin and colored ghost treatments. The supplied Fab VFX Transition Research report describes the public demos and limitations; the screen-space implementation here is our own, not the vendor's technique or source.

## Use

Add a hypershader filter to a video source and select Temporal Ghosts.
Choose one to four ghosts, capture spacing, per-age decay, tint and mix.
The default luma key isolates bright moving content. Optional Sight
subject matte mode stores the capture-time mask, rather than applying
the present mask to historical silhouettes. Missing Sight matte
returns the original image and invalidates ghost state. Enable Clear /
hold empty to discard captures; release it to start again.

## Implementation

Five named passes reuse the existing bounded filter scheduler. A small
1/8-resolution RGBA16F clock stores an exact 64 Hz quantized timestamp,
valid capture count, shift flag and isolation mode. The four 1/4-resolution
RGBA16F history surfaces are independent captured frames, not accumulated
feedback. Shifting and retention copy texels using integer Load; the
initial filtered-copy implementation failed byte-exact freeze because
repeated resampling could change the stored image.

Captures advance on the requested interval in shader time (global
speed controls the clock). A large clock discontinuity, graph reset,
clear, bypass or isolation-mode change reseeds the history. The clock
wraps at 32 seconds; arbitrary jumps by whole clock periods are not
detected. Capture spacing is quantized to 1/64 second and limited by
actual rendered frames. Reverse playback is not a reverse history replay.

Oldest-to-newest alpha compositing applies age decay and tint; the
current keyed foreground occludes historical ghosts. On ordinary
opaque inputs, luma-key mode leaves dark background available for
the trails. Current and stored content come from the real source;
there is no generated duplicate geometry, CPU pixel readback or
extra capture engine. The existing graph allocator owns all buffers.

This is an afterimage **filter**, not yet a temporal A/B transition.
Four quarter-resolution taps and a clock require roughly 8.41 MiB of
persistent RGBA16F texel storage at 1920x1080, before allocator overhead
and the existing upstream capture. Physical GPU time is not measured.
Actual Sight subject capture, flow advection, translucent/HDR content
and cross-platform rendering remain unqualified. Do not advertise
them as verified; missing-Sight behavior is verified. This implementation
does not import vendor code or assets.

## Verification

Run `scripts/verify-temporal-ghosts.sh /path/to/hypershader.so /path/to/data`.
The real module receives four temporally spaced bright regions followed
by a fifth current position. The probe measures independent historical
pixel values, count response, byte-identical held frames, expiration
after input disappears, clear and missing-matte passthrough. Linux
software OpenGL only. The release pin records the exact shader bytes.
