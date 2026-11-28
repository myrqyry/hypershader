# Waveform trigger

The Phosphor Oscilloscope preset is a native PCM display. Its default
Free-running mode retains the previous FFT-sized waveform window and
8-bit PCM encoding. Enable Waveform Trigger in OBS source/filter
properties or the Play dock on an audio-capable shader instance.

- Trigger: Free-running, Rising edge, or Falling edge.
- Trigger Level: -95 to +95 percent of full-scale PCM. Zero is the
  zero crossing, independent of the shader's visual Waveform Gain.
- Hysteresis: 1–20 percent (default 2). A rising trigger must first
  visit the lower arm threshold, and a falling trigger the upper arm
  threshold. Nonfinite samples cannot arm or form a crossing.
- Triggered Window: 256, 512, 1024, 2048 or 4096 samples, independent
  of FFT size. At 48 kHz, 1024 samples span about 21.3 ms.
- Without a Trigger: use the latest selected sample window
  (Free-running), or output a neutral trace (128 in the R8 texture).
  When capture is stale, both triggered fallback policies go neutral.

The selected crossing is at texel 256 of the waveform row, with
approximately half the displayed interval before and half after it.
The renderer's Horizontal Zoom can magnify this center. The worker
selects the newest eligible crossing with a full pre/post window,
within a bounded 8192-sample search in the existing 16384-sample
mono PCM history. It interpolates fractional crossings and output
samples, so a periodic input is aligned to sub-sample phase instead
of rounding to the nearest PCM sample. This is a visual trigger,
not pitch detection, a frequency synthesizer or a reconstruction
of missing samples.

The existing 512x2 GS_R8 audio texture contract is preserved:
row 0 is FFT magnitudes, row 1 is PCM. Triggering is per instance,
and affects every texture consumer of its waveform row; FFT,
bands, loudness, tempo, and onset analysis do not change. There
is no additional capture callback, FFT, allocation, GPU readback
or render-side mutex. The bounded search and row interpolation run
outside the existing audio-results lock on the audio worker.
Settings revisions and route epochs reject outdated results.
Triggered output requires recent PCM and worker results (250 ms);
hidden, disabled, disconnected or stale instances return a neutral
waveform. Default free-running mode retains its previous behavior.

Saved settings: scope_trigger_mode (0/1/2), scope_trigger_level
(percent), scope_trigger_hysteresis (percent), scope_trigger_samples,
scope_trigger_fallback (0 free-running, 1 neutral). No shader files,
runtime data assets or existing IDs are changed. Invalid saved values
fall back to safe defaults. The native hypershader_scope_status
procedure returns triggered and state (0 free, 1 waiting, 2 fallback,
3 locked) from the latest recent rendered snapshot, without taking
a graphics or audio lock. Play displays the same status.

Qualification uses deterministic C tests (ASan/UBSan) for slope,
hysteresis, wrap, fractional crossings, nonfinite inputs, fallback
and legacy encoding. The actual OBS PCM fixture renders the shipped
Phosphor scope and checks stable phase at 440 Hz, falling/rising
slope, nonzero threshold, window change, fallback, stale capture,
return to free mode and source lifetime. The Qt fixture exercises
the native property controls in Play and real lock/wait state.
Existing spectrum, spectral history, music/tempo and render-settings
regressions are retained.

This is a mono visual scope, not a calibrated measurement instrument.
The 512-point 8-bit row is limited by its resolution and linear
sampling; there is no anti-alias filter, hardware synchronization,
single-shot acquisition, trigger holdoff, or persistent last-trace
hold. Complex/polyphonic input may still move between eligible edges.
A PCM discontinuity or dropped packet is not reconstructed. Stereo
scope/Lissajous is a separate follow-up.
