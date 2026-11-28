# Stereo analysis and vectorscope

Select the **Stereo Vectorscope** source shader for a native Lissajous
overlay. It enables Stereo Analysis and OBS mix capture by default,
unless you explicitly override either setting. To analyze an individual
OBS audio source instead, choose it in the normal audio source picker
and use Source input mode. Other audio-capable shaders can opt into
**Stereo Analysis** in native properties or Play.

The vectorscope rotates the left/right coordinates into mid/side space:
horizontal = (L - R) / 2, vertical = (L + R) / 2. Identical channels
draw a vertical line, opposite-phase channels a horizontal line,
and equal-energy quadrature signals a circle. Single-channel audio
draws a diagonal. Silence is a center dot; missing/stale capture
clears the trace (the optional graticule remains). Display Zoom,
Phosphor Glow, Opacity, Graticule and Phosphor Color are ordinary
shader controls. This is not a phase correction or audio effect.

## Shader interface

Declare only the needed native uniforms explicitly in your shader.
The existing standard include and 512x2 R8 FFT/mono texture are
unchanged. Stereo Analysis must be enabled to receive these values.

| Uniform (float) | Metadata @audio tag | Range and meaning |
| --- | --- | --- |
| audio_stereo_left | stereo_left | 0..1 left RMS |
| audio_stereo_right | stereo_right | 0..1 right RMS |
| audio_stereo_correlation | stereo_correlation | -1..1 normalized zero-lag inner product |
| audio_stereo_width | stereo_width | 0..1 square root of side-energy fraction |
| audio_stereo_balance | stereo_balance | -1..1 (right RMS - left RMS) / sum |
| audio_stereo_valid | stereo_valid | 1 fresh paired capture, 0 unavailable |

RMS and correlation use the most recent up to 1024 captured frames,
with nonfinite samples replaced by zero and samples clamped to
[-1,+1]. Correlation is zero if either channel has negligible energy.
Width is sqrt((sum(L-R)^2)/(2*sum(L^2+R^2))). Silence has width zero
and balance zero. These are visual analysis metrics, not calibrated
loudness or DC-removed correlation.

Declare uniform texture2d hs_stereo_pcm for a separate 512x1 R8G8
texture (R=left, G=right, decoded as sample*2-1). Values are paired
nearest samples from the same window. Neutral bytes are 128; check
audio_stereo_valid before use. Declare uniform texture2d
hs_stereo_scope for a 128x128 R8 raster of the same paired points,
connected in capture order. Both textures use native OBS texture
uploads and are rebound per graph pass. The latter avoids tracing
hundreds of segments per output pixel. Both are allocated lazily
only when the loaded effect declares the corresponding uniform.

Play displays live left/right RMS, correlation and width. The
native hypershader_stereo_status procedure returns enabled, valid,
left, right, correlation, width and balance. It uses a nonwaiting
try-lock and can return unavailable during a concurrent publication.

## Capture and cost

The existing capture callback copies pairs into a bounded SPSC
queue only when enabled. Mono duplicates its available channel.
For multichannel input, these are the first two planes delivered
by OBS; mix capture explicitly requests stereo conversion, not
separate surround analysis. Muted selected sources produce zeros.
The existing mono mix/FFT/onset/scope path is not modified.

The queue holds 4096 paired frames and the worker retains the last
1024. Route and opt-in generation tags reject old frames; overflow
drops incoming frames rather than overwriting unread frames.
Stereo metrics, 512-point encoding and a bounded line raster run
on the existing audio worker outside its results lock. The result
is published under that lock; the graphics owner copies a new
result only once and uploads each requested texture once per new
publication. No extra audio callback, FFT, render-side mutex,
GPU readback or per-frame settings lookup. Invalid/disabled or
stale (250 ms) results clear the scalar and texture snapshots.
Preallocated per-instance stereo storage is approximately 115 KiB,
including the queue and worker/render snapshots; disabled instances
do not perform analysis or upload stereo textures unless an effect
explicitly requests a neutral texture.

## Qualification and boundaries

ASan/UBSan checks cover paired overflow, mono, mute, generation
rejection, finite values, metrics/geometry, and concurrent 100,000
paired-frame transfer. Native Linux libobs/OpenGL fixtures measure
real PCM and actual rendered preset geometry: identical channels
correlation +1/width 0 and vertical extent 181 px; opposite phase
-1/width 1 and horizontal extent 181 px; quadrature correlation 0,
width .707 and 129x129 px. Left-only and silence also pass.
A separate native shader validates scalar and metadata correlation
plus real RG texture channel pairs. Source removal/replacement,
stale input, disable/re-enable and OBS master mix are tested. A real
three-technique BufferA/BufferB/Draw source additionally checks the
paired texture and metrics across consecutive graph renders.

The feature is a visual vectorscope and channel metric layer, not
sample-accurate measurement, a surround analyzer, frequency-specific
phase meter, persistence/history display or audio correction. It
does not reconstruct dropped samples. The explicit synthetic
mono test-tone setting is not a separate stereo capture producer.
Physical GPU and Windows/macOS behavior are not qualified.
