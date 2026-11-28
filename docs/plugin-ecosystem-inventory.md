# Four-plugin ecosystem: implementation inventory

2026-11-28 targeted local source inventory for the analysis work.
Revisions identify inspected checkouts, not published releases or
installed binaries. This is not an exhaustive source-code audit.

| Project | Inspected revision | Relevant current implementation |
| --- | --- | --- |
| HyperShader | b02f767 (feature/source-render-graphs) | Native deterministic source/filter/transition shaders, persistent graphs and feedback, audio FFT/beat/tempo/stereo/scope, reactive sprite, output compositor, control bus, MIDI/OSC, vendor API, optional Sight tracking/matte/depth/flow/motion/text inputs and native inference fallback |
| HyperDSP | 804005d (main) | Prepared audio processing and graph runtime, FFT/spectral filters, monitor waveform/spectrum/stereo, dynamics/gates, pitch tracker in vocoder, native retro speech, external Sound and Sight modulation consumers |
| Live Latent Lab Sight | 5f3f8db (dev), a5912fc (public checkout) | Neural tracking, depth, cutout, preprocessors, optional neural render/diffusion, deterministic motion and tracking utilities, shared versioned snapshot/receiver, Value Router, VRM/Live2D |
| Live Latent Lab Sound | 9c60855 (public checkout) | YAMNet, STT/TTS, stem models, DDSP neural timbre/pitch status, RVC, audio diffusion, typed versioned speech/classification broker |

The user-defined architecture is deterministic/neural × visual/audio;
local analysis is welcome where it serves the plugin's purpose.

## Connections already present

- HyperShader's sight_client.h consumes Sight tracking inventory and
  snapshot v1; filter-hypershader.c also consumes matte, depth, flow,
  motion and text snapshots. Keep that path instead of starting another
  model for the same shared result. Native fallback still has a purpose.
- HyperDSP external_inputs.cpp consumes Sound category signals and Sight
  tracking/motion via existing versioned OBS procedures.
- Sound sound_signal_list_v1/read_v1 provides transcript, classification
  and speech snapshots; DDSP sound_ddsp_status_v1 provides pitch_hz and
  power_db separately. The broker does not currently expose generic
  deterministic spectral centroid/rolloff/pitch streams.
- HyperDSP framework/dsp/pitch_tracker.hpp implements fixed-storage YIN
  voice-range pitch estimation. MonitorSpectrum analyzes a Hann-windowed
  snapshot for the graph monitor. Neither currently provides centroid or
  rolloff as a reusable signal contract in the inspected source.
- HyperShader now reuses the HyperDSP pitch class, with its own bounded
  history wrapper and full-spectrum anti-alias admission. It computes
  centroid/rolloff from its existing FFT on demand. No sibling build or
  runtime dependency, no additional capture.

Future opportunities: portable deterministic spectral kernels if both
plugins need the same measurements; optional Sound category/transcript
consumption in HyperShader through the existing broker; gesture,
blendshape and motion extensions using Sight's actual snapshot contracts.
Do not add duplicate providers or mandatory links merely because an
interface could be shared. Qualify actual consumer paths when useful.

HyperDSP had unrelated uncommitted builder changes during inventory;
no sibling repository was changed by this batch.
