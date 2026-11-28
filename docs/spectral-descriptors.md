# Spectral descriptors and monophonic pitch

Native effects may explicitly declare the following float uniforms.
The corresponding metadata tags can drive shader-owned floats.

| Native uniform | Metadata @audio tag | Value |
| --- | --- | --- |
| audio_spectral_centroid_hz | spectral_centroid_hz | Power-weighted mean frequency in Hz |
| audio_spectral_rolloff_hz | spectral_rolloff_hz | First FFT bin reaching 85% cumulative power, Hz |
| audio_spectral_valid | spectral_valid | 1 if spectral power is sufficient, otherwise 0 |
| audio_pitch_hz | pitch_hz | Estimated monophonic fundamental in Hz, otherwise 0 |
| audio_pitch_valid | pitch_valid | 1 when a voice-range periodic estimate is accepted |

These are physical-frequency values, not normalized controls. Divide
by a suitable frequency range or use logarithmic scaling in the effect.
Existing audio_band, level, waveform and tempo units remain unchanged.
Both direct uniforms and metadata bindings request analysis automatically.
The standard include is deliberately unchanged; declaring only needed
uniforms avoids enabling pitch work for every shader. The existing
audio source/mix routing and workload admission still govern capture.

Centroid and rolloff reuse normalized magnitudes from the existing FFT,
including Nyquist, exclude the DC bin and double interior-bin power
for real PCM. They are based on the configured FFT window, not the
512-bin display texture. No extra FFT is performed. Rolloff is quantized
to the FFT bin spacing. Excluding DC is not the same as removing a
time-domain DC offset before windowing.

Pitch is a reuse of the exact bounded YIN-style PitchTracker class from
HyperDSP commit 23d3092 (src/framework/dsp/pitch_tracker.hpp, GPL-2.0
repository license). The extracted class is in src/audio/pitch-tracker.hpp;
the C ABI wrapper uses the latest bounded worker-owned mono history,
512 decimated frames at approximately 8 kHz (roughly 64–70 ms).
It performs no heap allocation or extra capture. The wrapper accepts
60–500 Hz; insufficient history, silence or no accepted period produces
zero. The original tracker uses a .15 normalized-difference threshold,
two low-pass stages and parabolic refinement. A separate gate requires
at least 1% of original non-DC spectral power at or below 1200 Hz
to reject high-frequency aliases. This conservative gate can miss
weak fundamentals. Complex music may produce octave errors or unstable
estimates: this is not a polyphonic note recognizer or neural F0 model.

The worker computes requested descriptors outside the existing results
lock and publishes with the route epoch and timestamp. The graphics
snapshot clears unavailable or older-than-250-ms values, and binds
the same snapshot on each graph pass. No new render lock, GPU readback
or settings lookup. Selected-source capture now uses the actual OBS
sample rate, as does mix capture; the cached rate is atomic. A host
audio format change requires the normal route/restart lifecycle.

Qualification: unit tests for spectral power, DC-bin exclusion, Nyquist,
nonfinite magnitudes, silence, wrapped history and pitch at 44.1/48/96 kHz.
Native software-GL PCM fixture checks rendered uniform values and the
pitch metadata alias at both 44.1 and 48 kHz, including 220, 440 and
6000 Hz tones, silence, reacquisition and stale capture. Independent metadata-only
and BufferA/BufferB/Draw fixtures also pass, as does a non-Qt build. This is not
physical-device or Windows/macOS qualification.

The reused tracker is a pinned source snapshot, not a runtime link to
HyperDSP. Keep future fixes synchronized or extract a common portable
kernel if multiple consumers need to evolve it. Sound's existing neural
DDSP pitch remains a different capability; its status is not silently
substituted for the standalone deterministic visual signal.
