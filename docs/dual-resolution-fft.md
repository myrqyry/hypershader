# Dual-resolution bass analysis

Native effects can declare these float uniforms or use their corresponding
metadata tags on shader-owned floats. Each band is a Hann-windowed,
power-integrated peak-equivalent amplitude, clamped to 0–1; a steady
0.7-amplitude sine well inside one band produces approximately 0.7.

| Native uniform | @audio tag | Range |
| --- | --- | --- |
| audio_bass_sub | bass_sub | 20–50 Hz |
| audio_bass_low | bass_low | 50–80 Hz |
| audio_bass_mid | bass_mid | 80–125 Hz |
| audio_bass_upper | bass_upper | 125–250 Hz |
| audio_bass_detail_valid | bass_detail_valid | 1 when the long result is fresh, otherwise 0 |

Frequency intervals include the lower edge and exclude the upper edge.
Finite mono PCM is clamped to [-1,1]. Adjacent bands naturally share
energy near crossover frequencies because of the window's finite
frequency response. These are not calibrated SPL or LUFS measures.

The original configurable FFT, default 1024 samples, continues to drive
all existing level, peak, band, onset and tempo signals. The additional
fixed 8192-sample Hann FFT reads the same worker-owned PCM history only
when an effect declares one of the new uniforms or metadata tags.
At 48 kHz it observes 170.7 ms and has 5.86 Hz bin spacing; at 44.1 kHz
185.8 ms and 5.38 Hz spacing. It publishes no faster than every 64 ms
and requires a complete history window; it is not zero-latency.
The legacy fast path runs independently at its existing cadence.
The long path intentionally does not substitute its result for the
existing eight audio bands, preserving existing effects and saved scenes.

The worker allocates the extra FFT resources lazily, releases them when
inactive or no longer requested and on worker exit. A failed FFT plan
is retried at most once per second. The input, output and window arrays
occupy approximately 96 KiB, excluding KissFFT plan/scratch storage.
There is no new audio callback, capture, worker, GPU readback or
render-thread lock. The additional computation is outside the existing
audio results lock; the completed five-value snapshot is copied under
that lock. Stale capture or result (>250 ms), route change, inactive
workload or absent demand clears the new rendered signals. Silence with
fresh full history is valid and produces zero amplitude. The synthetic
test tone is not a separate long-history producer. Analysis supports
8–96 kHz in code; native qualification covers 44.1 and 48 kHz.

For example, use audio_bass_sub for slow spatial displacement,
audio_bass_low and audio_bass_mid for distinct bass pulses, and
audio_kick or audio_peak for immediate transient accents. Use the
valid flag when a missing input must be distinguished from silence.
The standard include remains unchanged so old effects do not request
this additional computation.

The native fixtures use actual libobs PCM and software OpenGL to verify
35/65/105/180 Hz band separation, preserved short-path peak response,
silence, reacquisition and stale invalidation. No physical-device,
high-rate host, Windows/macOS or sustained many-instance performance
qualification is implied.
