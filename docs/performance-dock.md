# hypershader Play dock

## Design

One shared UUID-selected instance across Play, Library and Builder. Automatically select the sole available
instance, otherwise retain the explicit UUID selection. Never guess among
multiple live targets. Read compiled native property schema only after the
selected logical path has completed compilation. Every edit checks the
current UUID, path and compile revision. A pending/failed compile disables
the editor. The normal OBS property panel remains available.
Empty targets and incompatible Library roles have explicit guidance.
Polling does not replace a focused editor, active slider drag or open
combo popup. A completed edit can rebuild the form while restoring focus
to the same control and compiled instance; stale targets cannot receive
the edit. Variation locks have visible labels.

- Play: bypass, global time freeze/resume, typed controls and requested
  input routing; the status strip reflects actual recent render and PCM
  timestamps plus available Sight/texture data, not merely settings.
- Variations: bounded float sliders only, declared ranges and quantized
  random steps, per-control locks; no source routing, integer modes, or
  unbounded fields changed. Captured A/B and one-step undo are session-local
  and cleared on target or compile revision changes. Morph commits on
  release (keyboard changes commit directly) rather than causing expensive
  source updates on every mouse event.
- Modulation: up to eight independent routes per instance stored in scene settings and bound
  to the exact shader path. Oscillator is bipolar; measured signals add a
  nonnegative excursion as a fraction of the declared range. All outputs
  clamp to the uniform's declared bounds. Inactive signal returns to
  saved base; audio PCM freshness expires after 250ms. No new inference
  or capture path, no per-frame settings writes. Source bindings stay
  explicit. Sight motion reads the existing source-local producer and
  pinch reads the chosen channel; missing input remains at base.
- Library: compatible role-matched installed native effects load without
  copying into a managed revision. Existing exact-path async compiler
  tracking and rollback on failure are shared with Builder. Other files
  remain editable through Builder. No new assets or models shipped.

## Custom formula driver

Select a bounded float parameter, choose **Custom formula**, enter a
mathematical expression and Bind/Update route. Rate is 0.01–10 Hz,
depth is 0–100% of the declared parameter range. The signed curve is
added to the saved base slider and the result clamps to that range.
The existing time accumulator supplies phase, so Freeze time also
freezes custom curves. The original cosine oscillator is unchanged.

Examples: `sin(2*pi*p)`, `sin(2*pi*p)^3`, `1-4*abs(p-0.5)`,
`sin(2*pi*p)+0.25*sin(6*pi*p)`, `floor(4*p)/2-1`, `0.5`.
Here p is cycle phase 0–1; pi and e are available. Same bounded
scalar grammar as HyperDSP: arithmetic, parentheses, sin, cos, abs,
sqrt, floor, ceil, exp, ln, log, tan, atan and tanh. No scripts,
arbitrary code, callbacks or comma sequences. Formula text is at
most 256 UTF-8 bytes; the 256-point curve is clamped to ±1 and
linearly interpolated across the seam. Nonfinite sampled values,
including the right endpoint, reject the expression. Sampling
does not establish continuous finiteness between points.

The Qt editor validates on its UI thread before binding. A lazy
source-owned worker compiles saved settings and deduplicates the
eight possible expressions, without holding its mutex during
parsing. On draw, the renderer takes one nonblocking fixed-size
snapshot and matches the current expression exactly. Invalid,
pending, unavailable or contended snapshots leave the saved
parameter unchanged. No parser, evaluation of expression trees,
worker wait, or heap allocation is added to the formula sampling
path. Settings updates use a short control mutex; the pre-existing
matrix settings reader remains unchanged in its ownership.
Changing formula or frequency is not crossfaded.

The new driver ID is 19 and existing IDs 0–18 remain unchanged.
Each route persists optional perf_mod_formula text in the existing
primary/extra route format and is still bound to the exact shader
path. Older builds cannot read driver 19; if it is the primary
route, the old reader will not load the extra routes either.
Saved non-formula routes remain compatible.

The compiler is an exact pinned HyperDSP source snapshot, not a
separately rewritten grammar. TinyExpr notices accompany the
runtime package; see vendor/formula-core/PROVENANCE.md. The C++20
core is isolated behind a C ABI from the C17/C++17 plugin code.

Verification: actual Qt/libobs Performance panel and Mesa draw
fixture. Old module produced base red 64 for both custom values.
New module produced 128 for 0.5, 64 for sqrt(-1), 32 for -0.25
(base 0.25, depth 50%). Formula edit/invalid Bind/saved restoration,
existing lighting, audio, oscillator and look controls passed.
Standalone cache and matrix tests passed, including deduplication,
replacement, invalid entries and clearing. Other panel harnesses
(data, gesture, Timeline) compiled and linked; their external
provider runtime suites were not repeated. No hardware GPU formula
run, full native suite, live installation or cross-platform
qualification in this pass.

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
   One driver per bounded float; up to eight routes per instance. Shader-owned audio
   mappings and host-owned uniforms are not targets for the new driver.

A lazily started worker reads at up to 10 Hz, with a fixed 128-byte buffer
for scalar JSON. The draw path uses a nonblocking cached read and a
monotonic expiry deadline. Unavailable, expired, nonnumeric, oversized,
nonfinite or contended reads use the saved base control. Unbinding stops
polling; the idle worker is joined at destruction. Bound instances continue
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

Not implemented: authored look collections, persistent A/B snapshots,
multiple drivers summed into one parameter, attack/release controls, animated library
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

### Hardware and installed-package qualification

On 2026-12-11, the formula feature at 6f208bb passed the full
Performance-panel probe on both Mesa llvmpipe and NVIDIA RTX 2070
SUPER (620.73.04). The old and new modules originally produced black
probe pixels on NVIDIA because its compiler removed unused TEXCOORD0;
the test fixture now uses the coordinate in the unmeasured green
channel. The probe explicitly renders before checking the one-second
telemetry freshness window. Neither change modifies production code.

To repeat the hardware probe from a GPU-backed X display:
```sh
HS_TEST_SOFTWARE_GL=0 HS_TEST_LOG=/path/to/full.log \
  scripts/verify-performance-panel.sh /path/to/hypershader.so /path/to/data
```
Default remains isolated software Xvfb. Set TMPDIR to a spacious drive
for disposable fixtures. Verify the adapter in the log, not just the
requested setting.

Mesa formula pixels 128/64/32 and NVIDIA 127/64/32 (positive,
invalid, negative). URL Source provider integration passed; Timeline
passed 65/65 checks. Installed JKPS provider did not expose its
gesture recording buttons and failed its path tests on both the
previous installed binary and the new module. This separate provider
compatibility issue is unresolved, not counted as a pass.

Installed the qualified module in both existing module locations,
plus TinyExpr notice and updated notice index, preserving all other
installed assets (including two installed-only shaders). Previous
package retained for rollback. Installed NVIDIA repeat passed the
entire panel probe, with checksum verification; the first installed
run passed formula, lighting and audio but failed bypass/freshness.
The intermittent bypass/telemetry failure has not been root-caused.
The full native suite, actual Colorway visual audit and other OS
builds have not been rerun. No push.
