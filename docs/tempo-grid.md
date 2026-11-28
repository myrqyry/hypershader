# Tempo grid

The Play dock has an instance-local Tempo section.

- Auto uses the existing audio onset estimator. With no adjustment,
  its shader uniforms and next-beat trigger retain their original
  worker-snapshot/onset behavior.
- Locked uses a monotonic clock independent of PCM, with an editable
  base BPM of 30–240. Choosing Locked uses a confident detected BPM if
  available, otherwise the saved manual BPM (default 120).
- Tap measures the intervals between successive taps. The first tap
  primes the estimator; the second establishes a BPM and activates
  Locked. A median of up to five recent intervals rejects outliers.
  Intervals below 250 ms are ignored; a gap above two seconds starts
  a new sequence. Each accepted estimate anchors the base grid to the
  newest tap; the existing multiplier and phase offset remain applied.
- ½×, 1× and 2× affect the selected grid, not audio playback speed.
  The effective tempo is 15–480 BPM. Half-time uses an eight-beat
  base cycle, so it does not reset incorrectly every four input beats.
- Phase minus/plus delay/advance by 1/16 of an effective beat, with
  offsets bounded to ±one beat. Reset clears the offset. These are
  deliberate phase adjustments, not a tempo change.

Settings persist per source instance: perf_tempo_mode (0 Auto, 1
Locked), perf_tempo_bpm, perf_tempo_rate (0 half, 1 normal, 2 double),
perf_tempo_nudge (integer sixteenths). A manual BPM edit preserves
the base-grid position; the clock reanchors on load or tap. There
is no shared transport or saved wall-clock epoch. Freeze time
continues to govern shader animation time, not the tempo grid.

## Shader and morph behavior

audio_bpm, audio_beat_phase, audio_bar_phase (four effective beats)
and audio_beat_confidence, including their @audio metadata aliases,
receive one effective grid snapshot for all passes in a draw.
Locked has confidence 1 because the grid is explicitly specified,
not because an audio detector has classified a beat. Real audio
kick, snare, flux, level, beat impulse and envelope are never
fabricated or modified by a manual tempo. Adjusted Auto extrapolates
the existing worker's eight-beat position within a fresh 250 ms
PCM/analysis window. Without fresh confident detection it does not
trigger a quantized morph, and stale adjusted-auto timing is zero.

Next-beat morphs (Play, native Look hotkeys or vendor) use the
effective manual/adjusted grid boundary, or the original fresh
confident onset when Auto is unmodified. A newly changed grid does
not report a boundary preceding the change. There is no sample-
accurate scheduling; the start is evaluated at the render frame.
Waiting morphs retain the existing eight-second timeout.

The native hypershader_tempo_tap procedure accepts no input and
returns ready and bpm when an estimate is available. Call from a
control/UI thread, not an audio or graphics callback. The
hypershader_tempo_status procedure returns valid, bpm, phase, bar
and confidence from the last recent render. It does not enter the
graphics context. Tempo config is cached when OBS publishes
settings; the render path adds no new mutex, settings lookup, FFT
or allocation. The audio worker's additional phase and timestamp
are copied inside the existing snapshot lock.

## Qualification

Deterministic UBSan clock checks cover tap debounce, median and
timeout, BPM edits, half/double, phase nudge, eight-beat wrap, invalid
values and stale/low-confidence auto. Real native OBS source tests
measure shader BPM/phase pixels and matching metadata alias, silence,
tap persistence, rate and phase change, and a locked next-beat morph
without PCM. A real attached-filter PCM fixture acquires a 120 BPM
bass pulse train and checks normal/half/double rendered values and
stale fallback, with explicit teardown. Actual Qt controls test
editing, phase adjustment, source isolation, restoration and
tap immediately after switching back to Auto. Existing onset,
morph and controller regressions are rerun.

The clock is per-instance, not shared across OBS sources or external
MIDI clock. No dedicated tap/phase hotkey, external clock sync,
hardware latency, non-Linux runtime or physical GPU qualification
is included in this item. The Play UI requires Qt; the clock, native Tempo Grid properties and
native procedures do not. The native properties expose the four
saved controls; Tap is available in Play or via the native procedure.
