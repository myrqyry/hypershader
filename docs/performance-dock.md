# hypershader Play dock

## Design

One shared UUID-selected instance across Play, Library and Builder. Never
guess a live target. Read compiled native property schema only after the
selected logical path has completed compilation. Every edit checks the
current UUID, path and compile revision. A pending/failed compile disables
the editor. The normal OBS property panel remains available.

- Play: bypass, global time freeze/resume, typed controls and requested
  input routing; the status strip reflects actual recent render and PCM
  timestamps plus available Sight/texture data, not merely settings.
- Variations: bounded float sliders only, declared ranges and quantized
  random steps, per-control locks; no source routing, integer modes, or
  unbounded fields changed. Captured A/B and one-step undo are session-local
  and cleared on target or compile revision changes. Morph commits on
  release (keyboard changes commit directly) rather than causing expensive
  source updates on every mouse event.
- Timed morphs: capture A and B (or recall a named Look then capture it),
  choose 0.1–60 seconds, and play either direction. The graphics owner
  evaluates a monotonic smoothstep curve over pre-resolved bounded float
  endpoints once per render; every graph pass sees the same value.
  Normal progress polling reads one atomic token/state/progress snapshot.
  No per-frame settings writes or additional render mutex are introduced.
  Start/stop/final acknowledgement synchronize with the graphics context.
  Completion commits the destination once to source settings, with undo;
  stopping restores the original saved base. Changing target/revision,
  bypassing, or editing a participating base cancels. Completion checks the
  current visible native control schema. The final overlay retires even
  when OBS coalesces the completion update with a subsequent edit.
- Next beat: opt in with the checkbox and an explicitly selected, active
  audio source. The existing FFT timing estimator must publish a new
  kick-band onset with confidence at least 0.66 and fresh PCM (250 ms).
  If no qualifying onset arrives within eight seconds the run cancels,
  rather than launching out of sync. This synchronizes launch to detected
  onsets, not predicted sample-accurate beats or bar boundaries; duration
  is still in seconds. The estimator is not a universal drum classifier.
- Named Looks: save the currently selected instance's bounded shader sliders
  under a user-defined name, recall with one-step undo, or explicitly delete.
  Looks persist in OBS source settings and are scoped to the exact logical
  shader path. Selecting another shader or instance never imports its looks.
  On a changed property schema, only still-compatible visible bounded sliders
  are applied and values are clamped to their current declared range.
  Recalling a look never changes routing, modes, modulation bindings or the
  shader file. Names are case-insensitively unique per shader; save does not
  overwrite a duplicate. Up to 64 looks across shaders per instance,
  256 values per look, 80-character names, and a 512 KiB serialized cap.
  Unsupported or damaged storage is not silently overwritten. A/B endpoints
  and undo remain session-local; recall then Set A or Set B to use a saved look.
- Modulation: up to eight independent parameter routes per instance stored
  in scene settings and bound to their exact shader paths. Select a bounded
  parameter, choose its driver, and Bind or Clear route. Bound parameters
  are marked in the selector. Each parameter has at most one route. The
  original scalar settings remain the primary slot, with up to seven
  additional records in perf_mod_extra_routes across shader paths. Oscillator is bipolar; measured signals add a
  nonnegative excursion as a fraction of the declared range. All outputs
  clamp to the uniform's declared bounds. Inactive signal returns to
  saved base; audio PCM freshness expires after 250ms. No new inference
  or capture path, no per-frame settings writes. Source bindings stay
  explicit. Sight motion reads the existing source-local producer and
  pinch reads the chosen channel; missing input remains at base.
- Live slider overlay: the ordinary editable handle and spin box continue
  to display the saved control. A second, paint-only marker beneath the
  track displays the evaluated bounded float uniform, including modulation
  and active timed morphs. Hover for its numerical value. Missing/stale
  modulation input displays the actual base fallback; clearing a route or
  finishing a morph removes its marker. Markers follow the Qt palette and
  do not intercept mouse/keyboard interaction. The visible Play dock polls
  at 20 Hz; hiding the dock stops polling. No interpolation is synthesized
  on the UI side.
- Library: compatible role-matched installed native effects load without
  copying into a managed revision. Existing exact-path async compiler
  tracking and rollback on failure are shared with Builder. Other files
  remain editable through Builder. No new assets or models shipped.

## Data Source driver

The optional provider ABI comes from the local URL/API Source fork
(`obs-urlsource`, commit `8a014f3`). The copied public C ABI is in
`src/interop/urlsource_snapshot_v1.h`; no build-time provider dependency.

1. In URL Source, configure a request with a JSON Pointer selecting a single
   numeric or boolean value, and enable **Share parsed data with OBS plugins**.
   For a data-only provider remove output mappings. If needed, explicitly
   enable background operation so it continues polling while inactive.
2. In Play's Modulation group, choose a bounded float parameter, driver
   **Data Source · value**, provider and maximum age, then Bind.
   Refresh the panel if a provider was just created. The saved UUID survives
   renaming; a missing provider does not silently select another source.
3. The selected result is applied directly (true/false become 1/0), clamped
   to the declared range. Depth and frequency are not used for this driver.
   Multiple independent parameters can use different providers. Shader-owned audio
   mappings and host-owned uniforms are not targets for the new driver.

One lazily started worker per instance polls distinct provider UUIDs at
up to 10 Hz, with a fixed 128-byte buffer for scalar JSON. Identical
provider UUIDs share a poll even with different maximum ages. Each
route retains its own expiry policy. The draw path snapshots all
provider values in one nonblocking cached read per render. Unavailable, expired, nonnumeric, oversized,
nonfinite or contended reads use the saved base control. Unbinding a provider stops polling it when no remaining route needs it;
the idle worker is joined at destruction. Bound instances continue
to poll their cached provider while hidden; the consumer never activates
the provider or performs networking. The default freshness limit is 5 s
(configurable 100–60000 ms); removal and opt-out are seen on the next
consumer poll, or earlier if the cached value expires. No claim of hard
real-time delivery. JSON strings, arrays, and objects are not coerced into
numbers; select the exact scalar on the provider. Other plugins can reuse
the same provider without duplicating the HTTP request. No provider
installation or configuration is performed by hypershader.

## Verification

```sh
scripts/verify-performance-panel.sh /path/to/hypershader.so /path/to/data
```

Real Qt widget + isolated libobs/OpenGL checks:

- typed native controls, bounded variations, locks and selected instance
  safety; A/B numeric interpolation and undo; bypass and freeze/resume;
- named Look save/duplicate rejection/recall/undo, target isolation, real OBS source serialization and recreation, deletion; rendered red values 64 → 153 → 64 across recall/undo/reload;
- timed morph intermediate/final pixels, zero intermediate source updates, undo/stop/external edit, actual PCM next-beat launch;
- native status procedure; modulation UI bind and clear;
- actual shader pixel readback: saved base .25 (red=64), oscillator
  .75 (red=191), real selected PCM increases output (red=93 in this run),
  stale PCM and wrong shader return exactly to base;
- modulation-driven audio input picker visibility.

Full shipped shader corpus (34), live catalog, input visibility,
real PCM kick/snare, named multipass graph and existing dock/settings/builder
checks also passed on the staged Linux Qt/no-ML build. Direct Library load
uses the existing compiler/rollback infrastructure and was compiled and
statically checked; the full OBS dock GUI and live Sight modulation
producer have not been interactively exercised. Windows/macOS unqualified.

Not implemented: cross-instance/shared look libraries, persistent A/B snapshots,
stacked drivers on one parameter, attack/release controls, animated library
previews, favorites/recent history, MIDI/hotkey mappings or a live GPU
preview surface. These are separate follow-up capabilities.


### Data Source interoperability

```sh
scripts/verify-data-binding.sh /path/to/hypershader.so /path/to/hypershader/data /path/to/obs-urlsource.so /path/to/obs-urlsource/data
```

This starts a loopback HTTP server and loads both actual modules into
isolated libobs/OpenGL. It exercises the real Qt Play binding controls and
checks shader pixels through provider updates, clamp, wrong type, rename,
sharing opt-out, bool, stale and fresh values, removal and clear. The worker
fixture also tests inactive polling, mismatched UUID/age and scalar parsing.
The previous oscillator/PCM/Play tests remain separately runnable.
Linux Qt/no-ML only; other platforms and full production OBS sessions are
not qualified by these tests.


### Native morph regression

```sh
cc -std=c17 -Wall -Wextra -Werror -fsanitize=undefined -Isrc scripts/test-morph-clock.c -o /tmp/hs-morph-clock
/tmp/hs-morph-clock
bash scripts/verify-morph-graph.sh MODULE DATA
```

The graph fixture renders the same interpolated control independently into
BufferA, BufferB and Draw (RGB channels), rejects stale revisions and
unsupported controls, verifies 17 intermediate frames with matching
channels, and exercises coalesced endpoint/reset settings updates. The
Qt panel fixture also feeds actual synthetic bass PCM to the existing
timing worker and checks next-onset launch and persisted endpoint pixels.
These are Linux isolated libobs/OpenGL tests, not sample-accurate timing or
production hardware/OBS desktop qualification.

### Multi-route verification

The native URL Source integration probe binds two distinct real HTTP-backed
providers and an oscillator through the Qt Play dock. A single rendered
pixel reads RGB 191,102,153; an invalid second-provider value falls back
independently, recovery and clearing individual routes preserve the others,
and OBS source JSON preserves all three routes. The worker fixture checks
deduplicated polling with distinct freshness windows (three polls per UUID
in the measured run). The performance panel probe also renders real PCM
and an oscillator together, then verifies stale PCM returns red to 64 while
the oscillator remains green 153.

### Live slider telemetry contract

The native in-process schema procedure resolves exact parameter keys to
at most 256 immutable slots per compiled effect. The schema lookup uses
the existing graphics context only at form construction/rebuild and
checks the compiled path and revision. Subsequent polls use caller-owned
fixed-size storage, one bounded atomic snapshot attempt, and a generation
and 300 ms monotonic freshness check. Contended or stale samples are
discarded. Settings updates invalidate old snapshots, and the selected
source UUID is checked before applying values to widgets. The renderer
publishes the same evaluated control used for graph passes, not a separate
prediction or GPU readback. A failed downstream draw may still have an
evaluated uniform; this is not a presentation-success timestamp.

Publication is skipped for ordinary unmodulated controls; active entries
are updated only when their packed value changes. There is no additional
render mutex, per-frame allocation, settings access or source update in
this telemetry path. The native schema and snapshot procedures are
in-process implementation interfaces, not a public websocket API.

The Qt/libobs test checks the real 0.75 oscillator uniform alongside the
saved 0.25 thumb and spin box, preserves a drag, checks that no source
updates occur from polling, compares the painted widget pixels with and
without the annotation, and verifies expiry/recovery, stale generation
rejection and source selection isolation. The actual URL Source test checks
three simultaneous overlays (0.75, 0.4, 0.6), independent fallback and
route-specific removal.
\nExternal automation uses the optional [OBS WebSocket vendor API](websocket-vendor-api.md), sharing the same native controls and route storage.\n
External MIDI CC/note and loopback OSC input can drive independent
modulation routes. See [controller bridge](controller-bridge.md) for
transport setup, limits and native verification.

The Play dock also displays [sampled render and graph-memory telemetry](render-telemetry.md), with demand-driven nonblocking OpenGL timestamp queries where supported.

For an enabled filter, the Compare selector offers a temporary
[before/after wipe](compare-wipe.md). This changes live program output;
it is not a preview-only display.

[Per-instance Look hotkeys](look-hotkeys.md) provide four saved slot
assignments, each with Recall and Morph actions in OBS Settings →
Hotkeys. They can also be triggered by compatible MIDI/automation
plugins.

The [Tempo grid](tempo-grid.md) offers automatic or locked BPM,
tap tempo, half/double rate and phase correction. Locked/adjusted
tempo also drives next-beat morphs without replacing real audio
transients.

[Waveform Trigger](scope-trigger.md) mirrors the native audio properties in Play,
with a live locked / waiting / free-running fallback indicator when enabled.

[Stereo Analysis](stereo-analysis.md) is an optional requested-input
control with live channel RMS, correlation and width feedback.

Visual Response Smoothing adjusts level, peak and band signals only. A value of 0 uses the current analysis window; 1 holds the previous smoothed values until analysis state resets. Onset and tempo timing, FFT texture, waveform and actual audio remain independent.

[Output Change Limit](output-change-limit.md) in Global Overrides
optionally softens rapid final SDR pixel changes. Play displays
the actual native operating/bypass status. It can introduce trails
and is not a photosensitivity safety filter.

[Reaction calibration](reactive-sprite.md#live-threshold-calibration)
displays the actual post-sensitivity driver, effective opening
thresholds and live gate weights for native reactive shaders. It is
a read-only, theme-aware meter, not an output overlay.

[Named Sight expression drivers](sight-expression-drivers.md) let any eligible float parameter respond to a named face coefficient through the existing modulation controls.

[Sight neural tensor modulation](neural-tensor-drivers.md) binds real decoder tensor activity to existing float parameter routes without extra model inference on the shader side.
