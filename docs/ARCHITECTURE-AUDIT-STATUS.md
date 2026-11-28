# Architecture audit implementation ledger

2026-11-28 — original 100-item user-supplied architecture audit.
This is an implementation status index, not a claim that unreviewed items
are absent from the current code. Preserve original numbering; recheck
current code before each change. All items not explicitly marked verified
or partial below remain open for inspection and implementation.

## Rendering and graphs
- [x] 1. Multipass source graphs — existing 5bfb590; reverified 14-case native graph suite.
- [ ] 2. Multipass transitions.
- [x] 3. Transient passes and lifetime-aware allocations — fd3c56c: opt-in immutable transient and inclusive last-use descriptors; matching non-overlapping intervals share physical owners. Persistent history unchanged; budget counts physical owners. Actual native source/filter test: 4 vs 8 half-size pass targets, expected pixels and retained history. Invalid lifetimes reject without swapping; dead bindings use black. Explicit lifetimes, not automatic shader dependency analysis; visual Builder still persistent.
- [ ] 4. Optional mipmaps.
- [x] 5. Host render scale — 2a01400: opt-in 25/50/75/100% source/filter internal extent; full-size upstream/base/output, graph pass divisors relative to internal size, scale change resets history, physical budget accounts for scaled surfaces. Native 36/36 scale cases and 1 MiB admission recovery, full detail preserved at effect opacity zero. Transitions remain full resolution; no performance benchmark.
- [ ] 6. Universal spatial masking.
- [ ] 7. Expanded blend modes and alpha handling.
- [ ] 8. HDR and linear-light composition.
- [x] 9. Reset History action, hotkey and proc — 71df5aa: atomic per-instance request consumed before rendering; graph counters/read seeds reset, compatible surfaces retained. Filter/source normal feedback and named graph tested through property, hotkey and native proc (12/12), preserving edited gain and independent peer. Complementary cancel hotkey uses OBS source-pair API for private filters. Transitions excluded.
- [ ] 10. Subdivided mesh / instanced geometry.
## Performance and concurrency
- [x] 11. Update-time typed parameter snapshots — 46ba064 + bd524b1: cache numeric/color controls, modulation, reaction and animation/atlas config at update or compiled-effect swap; live signals evaluated once per render. Native interposition probe: 60/60 correct draws, settings retrieval 120 -> 0, value API calls 780 -> 0. This establishes the settings hot-path contract, not a whole-render zero-allocation or frame-time claim.
- [x] 12. Cache listed per-frame effect handles — 46ba064, graph and compositor tests.
- [ ] 13. Backend-safe MediaPipe readback — partial: c29f99e bounds capture/inference/upload to one outstanding slot and deduplicates video timestamps. 4f0242e uses a real Linux OpenGL fence, zero-timeout polling, map only after signal and 250 ms expiry; no double-buffering claim. Actual ONNX + llvmpipe native regular/composited filter probes passed, including forced readiness delays and held upload results. Other backends retain bounded synchronous staging, not qualified as nonblocking.
- [x] 14. SPSC audio race — af2940a, producer/consumer queue and worker-owned history, concurrent and real PCM probes.
- [x] 15. Audio source lifetime and teardown — 86fb457: worker detaches removed sources; strong ref retained only while callback registered for safe libobs teardown. Native deletion/replacement regression passes; intentionally not an unsynchronized weak-reference conversion.
- [x] 16. Lazy EnTT allocation — 2d91f24: allocate on compatible effect load, release on switch/teardown, GPU texture creation outside render. Native entity animation and allocation lifecycle regression passed; full catalog 39/39.
- [ ] 17. Hidden/disabled workload suspension — partial b365cde: showing/preview and direct-draw lease; audio callback admission, worker reset/backoff, Sight polling and ECS ticks gated. Native source/filter lifecycle, actual PCM pixels, fixture Sight endpoint, preview and direct draw, late filter attachment verified. 9ae0549 adds native inference capture/result generations, invalidation across suspension and graph/provider changes, worker-owned graph switch and safe binding fallback. Real ONNX regular/composited held-result probes passed four lifecycle changes, fresh detection recovered. Running model calls are not forcibly canceled; retained resources and initial synchronous model load remain.
- [x] 18. Single-pass GLSL translator — f11f0d0: one lexical traversal, existing 13 mappings, unchanged identifier boundaries and preserved comments/quotes/directives/continuations. UBSan lexical tests, synthetic output fingerprint equivalence, 2.62–2.71x isolated CPU speedup, native catalog and stdlib loader passed.
- [ ] 19. Stdlib include cache — POSIX implementation ee3553c: bounded shared immutable per-file text and parsed include plans, canonical path + high-resolution stat identity, 64 entries/2 MiB retained-buffer LRU. Native cold opens 2→1, warm 2→0 per library; edit/delete/recovery/metadata/order/managed revision/eviction verified. Windows conservatively bypasses cache pending native file identity implementation; automatic dependency watching is separate.
- [ ] 20. Aggregate VRAM admission budget — 840b199: shared graph logical-color-payload admission (default 1024 MiB, startup HS_GRAPH_AGGREGATE_MIB override); existing per-instance caps preserved. Graphics-context-owned reservation before allocations/nested capture, release after target destruction on resize/swap/teardown/failed render. Native source/filter competition and failure injection passed. Device-specific actual VRAM and non-graph assets not accounted for; hidden histories retain reservations, no fairness/eviction or settings UI.
## Play dock
- [x] 21. Persistent named Looks — ad13da3: source-owned, shader-scoped, versioned bounded-control snapshots; save/recall/undo/delete, duplicate-name protection, bounded storage and schema-safe recall. Native Qt/libobs source serialization/recreation and actual rendered pixels verified. A/B remains session-local; no global sharing.
- [x] 22. Timed/beat-quantized morphing — 656899d: native monotonic smoothstep A/B in both directions, 0.1–60s, next confident fresh kick-band onset, eight-second timeout, one final settings update/undo, stop and edit/revision cancellation. Atomic status snapshots and frame-consistent graph controls; actual PCM launch, render pixels, coalesced completion/reset and invalid-request isolation passed. Beat-duration/bar grids and sample-accurate synchronization not implemented.
- [x] 23. Multi-route modulation — ec7e828: primary legacy route plus seven additional shader-scoped records, one driver per parameter, shared signal snapshots, one data worker per instance and deduplicated provider polling. Native simultaneous PCM/oscillator and two HTTP-backed providers/oscillator, persistence and independent fallback/clear verified. Stacked drivers and multi-route Sight production verification remain separate.
- [x] 24. In-place Qt value updates — 4d76384; widget identity regression passed. JSON polling remains, form rebuild limited to schema/identity changes.
- [x] 25. Live modulation slider overlay — 0a24e26: paint-only native Qt marker with exact compiled-schema slots, bounded atomic samples, visible-only polling, stale/selection isolation, unchanged editable thumb. Actual oscillator, timed morph, three simultaneous routes, fallback/removal, painted widget and expiry/recovery verified.
- [x] 26. OBS websocket vendor API — b6fe0c3: optional post-load hypershader vendor, 11 allowlisted operations, bounded asynchronous UI-thread tickets, exact target UUID/path/revision, native named Looks/morph/route/history/bypass. Native ABI fixture and isolated actual OBS 32.2 CallVendorRequest, collection-switch cancellation and clean shutdown verified. No network-client or Timeline action UI qualification.
- [x] 27. MIDI and OSC bridge — 29c2f61: initial input bridge (Linux ALSA CC/note, Qt loopback OSC indexed slots), explicit start/stop, persisted routes, bounded atomic snapshots. Native UDP/ALSA simultaneous render verified; broader protocol, physical devices, MIDI on Windows/macOS and bidirectional features not qualified/implemented.
- [~] 28. GPU/VRAM telemetry — a94ef6a: sampled CPU callback and availability-checked Linux OpenGL GPU timestamp span, graph reservation/aggregate budget/scale/rejection in Play and vendor. Actual device VRAM, other GPU backends and hardware profiling remain open.
- [x] 29. Before/after wipe — 825ddaa: temporary live filter-output split, both directions, endpoints, auto expiry/cancel, post-history compositor, native/Qt tests.
- [x] 30. Per-instance hotkeys — 460a381: four stable Look recall/morph slots, saved assignments, source-scoped native OBS pairs, async UI dispatch, native/Qt/actual host verification. 818c1ed completes owner-independent Stop, guarded hotkey undo and Play/vendor interoperability.
## Audio
- [x] 31. Tap tempo, BPM lock, phase nudge and half/double — 1fe0ba9: per-instance auto/locked tempo grid, persisted mode/BPM/rate/nudge, median tap estimator, native property group and Play, real PCM/native shader/Qt qualification.
- [x] 32. Trigger-locked scope — 40e5694: worker-side rising/falling threshold, hysteresis, independently selected waveform window, interpolated center crossing, fallback/stale handling, native properties and Play state; real PCM pixels and Qt/non-Qt builds verified.
- [ ] 33. Stereo analysis and Lissajous.
- [ ] 34. AGC and noise gate.
- [ ] 35. Flash-rate reduction (not a safety guarantee).
- [x] 36. All native music metadata tags — 64fc25b, all tag mappings and real snare/kick/flux probes.
- [ ] 37. Dual-resolution FFT.
- [ ] 38. Spectral centroid, rolloff, pitch.
- [ ] 39. Audio update-rate and dead settings.
- [ ] 40. Sprite threshold preview.
## Sight and computer vision
- [ ] 41. Gesture triggers.
- [ ] 42. Standardized blendshape drivers.
- [ ] 43. Subject velocity and scale delta.
- [ ] 44. Canny integration or prune.
- [ ] 45. GPU persistent surface UV advection.
- [ ] 46. HypBR browser and manifest loader.
- [ ] 47. Multi-material atlas.
- [ ] 48. Depth-PNG channel decoding.
- [ ] 49. Metadata-driven ECS physics.
- [ ] 50. Sight diagnostic doctor.
## Shader API
- [ ] 51. Preprocessor line mapping.
- [ ] 52. Real font rendering.
- [ ] 53. Compound show-if expressions.
- [ ] 54. Opt-in stdlib controls.
- [ ] 55. 3D/volumetric/screenspace stdlib qualification.
- [ ] 56. Semantic-name texture bindings.
- [ ] 57. Expanded texture pool; validate backend limits.
- [ ] 58. 3D LUT input.
- [ ] 59. Rich range/vector/color metadata.
- [ ] 60. Authored factory presets.
## Native Builder
- [ ] 61. Syntax highlighting and gutter.
- [ ] 62. Clickable diagnostics.
- [ ] 63. Safe external live reload.
- [ ] 64. Local LLM — partial 60dabb8: bounded JSON and tokenizer initialization; actual Qwen BPE and model context contract still open.
- [ ] 65. Optional OpenAI-compatible provider.
- [ ] 66. Uniform metadata wizard.
- [ ] 67. Library favorites/recents/chips.
- [ ] 68. AI repair diff.
- [ ] 69. Live preview.
- [ ] 70. Recovered drafts.
## Visual Builder
- [x] 71. Existing toolbar/canvas bindings — inspected current setupEventListeners; earlier four browser smoke cases passed. No duplicate implementation.
- [ ] 72. Undo/redo.
- [ ] 73. Minimap.
- [ ] 74. WebGL2 preview adapters.
- [ ] 75. Simulated input controls.
- [ ] 76. Multipass/feedback graph nodes — partial: df62e68 persistent stages and previous/latest nodes; separate hs_history authoring not qualified.
- [ ] 77. Compound subgraphs.
- [ ] 78. Rich node properties.
- [ ] 79. Opt-in live OBS bridge.
- [ ] 80. Deterministic .hs export.
## Packaging and interoperability
- [ ] 81. In-dock .hs import/export.
- [ ] 82. Thumbnail generator.
- [ ] 83. URL source range mapping and smoothing.
- [ ] 84. URL source text/color.
- [ ] 85. Multi-channel JSON Pointer.
- [ ] 86. Foreign import wizard.
- [ ] 87. Collection manifest.
- [ ] 88. Scene dependency export.
- [ ] 89. Native transition pack.
- [ ] 90. Offline portability linter.
## Reliability and maintenance
- [ ] 91. Crash-resilient shader watchdog.
- [ ] 92. Cross-platform global cursor.
- [ ] 93. Windows/macOS real render tests.
- [ ] 94. Split monolithic runtime/UI units along verified seams.
- [ ] 95. Dead and duplicate utility audit.
- [ ] 96. Localization.
- [ ] 97. Structured logging and diagnostics — partial 70c96fc: teardown messages use OBS logger exclusively, no duplicate per-step config-file open/write/flush/close. Native source/filter teardown probe confirms start/end messages retained and sidecar absent; broader diagnostics work remains.
- [ ] 98. Optional hidden-scene channel activation with cycle prevention.
- [ ] 99. Parser fuzzing — bounded deterministic JSON cases added; broad fuzz/property coverage still open.
- [ ] 100. Versioned settings migration.

## Evidence and continuation

Local branch feature/source-render-graphs, previous baseline 049ffff.
Runtime commits 60dabb8, af2940a, 46ba064, 4d76384, 64fc25b.
Fresh Qt-enabled /tmp/hs-audit-qt-build and isolated staged payload.
Final catalog: 39/39 native Linux libobs/OpenGL cases, exit 0.
Graph suite: 14/14; actual Qt performance editor identity and PCM tests;
three filter, three source and one transition compositor regression;
musical onset and all-tag C tests; persistent Builder JS codegen,
native boundary and README links.
Evidence: /tmp/hs-audit-shipped-full.log, /tmp/hs-audit-cache-graph.log,
/tmp/hs-audit-compositor.log, /tmp/hs-audit-panel-final.log,
/tmp/hs-audit-meta-green.log, /tmp/hs-audit-final-*.log.

Next: qualify additional graphics backends for actual GPU readiness; Linux OpenGL
fence and bounded worker admission now verified with actual ONNX. D3D11/Metal
readiness and production hardware frame-time measurements remain open. Native
model initialization/mode changes still need separate lifecycle and thread review.
Graph lifetime/transient admission before expanding render scale and
transition scheduler. Universal spatial mask should reuse the existing
Sight path and preserve temporal history. No duplicate inference engine.
Keep output defaults compatible and qualify native pixels before commit.
No throughput measurements, TSAN qualification, live installation, model
inference, Windows/macOS validation, merge or push in this pass.

2026-11-28 second batch: 86fb457 and 2d91f24; evidence /tmp/hs-lifetime-red.log, /tmp/hs-lifetime-green.log, /tmp/hs-entity-red.log, /tmp/hs-entity-green.log, /tmp/hs-entity-catalog-full.log. Isolated Qt build, no install/push. Weak-only audio ownership intentionally not implemented; removed-source detach depends on running audio worker.

2026-11-28 third batch: bd524b1 update-time settings cache. Native Qt build; 39/39 catalog, 14/14 graph, 7/7 compositor, performance Qt/PCM/LFO/live edits, URL Source integration, entity lifecycle, audio oscilloscope/lifetime passed. All 21 reactive-sprite behavior assertions passed; script exit 1 from temporary-directory cleanup race after final PASS (not a render failure). New native call-count probe red 120 settings/780 value calls, green zero/zero, identical expected pixels 60/60 each. Evidence /tmp/hs-settings-{red,build,panel-green,data,two-buffer-graph,reactive-sprite,catalog,global-compositor,entity-lifecycle,audio-oscilloscope,call-count}.log. No production GPU benchmark, model-enabled inference, install, push or cross-platform qualification. Settings changes publish at libobs video update callback, not immediate synchronous obs_source_update.

2026-11-28 fourth batch: c29f99e and 4f0242e. Native ONNX 1.17.1 with existing local paired face models (staged only) + existing local face fixture. Baseline same timestamp six stages; new one or zero if busy. Deliberate upload hold: 15 results and 16 extra stages before, one and zero after. Linux OpenGL forced 16 not-ready polls, zero early maps/positive-timeout waits, two expired fences, recovered normalized face x=.4980 then blank=0. Regular and composited input pass, optional no-fence ONNX build passes, final Qt no-model build 39/39 catalog. Mesa llvmpipe rather than hardware GPU; no frame-time or Windows/macOS qualification. Optional GLVND link when OpenGL::OpenGL available; unsupported builds keep logged bounded synchronous path. Evidence /tmp/hs-readback-{red,green,pressure-red,pressure-green}.log, /tmp/hs-fence-{red,green,expiry,composite,fallback,catalog-full}.log. No install/push or model asset publication.

2026-11-28 fifth batch: fd3c56c transient pass planning and physical target reuse. Native source comparison persistent 8 vs transient 4 render target handles, 68 valid draws each, first red=3 last=204 green=153; filter 69 valid draws and 4 targets. Expired binding probe sampled black rather than active write target. Three malformed descriptors rejected, retained 20/20 frames each in both lanes. Unit budget/slot test under UBSan, 14/14 legacy native graph cases, 39/39 catalog, persistent Builder codegen passed. Evidence /tmp/hs-transient-{red,green,reject,final,filter,legacy,catalog-full}.log. No automatic dependency analysis, visual Builder UI, GPU memory telemetry, install/push, or cross-platform verification. Next graph history reset (#9), render scale and hidden workload gating; preserve persistent graph semantics.

2026-11-28 sixth batch: 71df5aa history reset. Baseline missing all three entry points, mature red=204; final every entry point resets first two draws red=10/20, peer stays 204, edited gain green=153, graph counter encoded blue=0/26. Source/filter × single-pass feedback/named graph all pass; hotkey release ignored, binding saved, pending cancel verified. Existing filter enable/disable hotkey, source feedback cycle, transient filter/reject and catalog 39/39 pass. Qt build Linux libobs/OpenGL. Single source hotkey API rejects private filters; paired reset/cancel registration verified. Locale pin updated. No install/push, Windows/macOS, Play dock button, or transition history support. Evidence /tmp/hs-history-{red,green,pair,final,hotkeys-final,feedback-final,transient-final,catalog-full}.log. Next render scale (#5) and hidden workload gating (#17).

2026-11-28 seventh batch: 2a01400 Render Scale, c8aa4b1 test-fixture teardown race. Native six lanes × six updates (100/75/50/25/100/invalid) all pass actual internal render target sizes and output pixels; histories seed blue=5 and mature=204, invalid setting keeps 204; full-res alternating 16/240 pixels intact under muted filter. Unit rounding and allocation arithmetic UBSan; actual graph budget-scale bypass=19 seed=3 mature=88 valid=34 bypass_again=14 restart=3. History reset 12/12; compositor 7/7 after fixing fixture pointer under graphics lock (failed delta 1193561 exactly old-vs-new fixture). Legacy graph 14/14 behavioral checks; wrapper exit 2 because script was modified while executing, current bash -n passes and new budget-scale case exits 0. Catalog 39/39. Evidence /tmp/hs-scale-*.log. Linux OpenGL software rendering, no real GPU timing, scaled MediaPipe backend qualification, transitions or push/install. Next #17 inactive workload suspension.

2026-11-28 eighth batch: b365cde inactive work gating. 250ms valid-draw lease; filter parent show/hide and attach/detach; no time/history semantic changes. Audio worker 21ms active/100ms maintenance while inactive; lock-free callback epoch/inflight guard and worker-owned reset; retained routes continue removal maintenance. Native red hidden Sight reads 32/33 and audio fresh=1; final source/filter reads=0 and audio fresh=0, resume silent red<=2, active PCM/Sight red=26 green=255; preview no draws 11/10 reads, direct render and late attach pass. Sight endpoint is deterministic fixture, actual libobs PCM/graphics. Final scope and lifetime, entity lifecycle, Qt performance/PCM/modulation pass. Music/beat and 39/39 shipped catalog passed pre-final guard refinement. No native MP in-flight cancellation, hardware CPU/GPU benchmark, TSAN, cross-platform, install or push. Evidence /tmp/hs-inactive-*.log. Next stale native inference result across activity/graph mode changes, then eliminate per-instance sync teardown file logging (#97) and other remaining audit items.

2026-11-28 ninth batch: 9ae0549 native inference generation ownership, 70c96fc teardown logging. Real ONNX baseline (prior fence build) held face across disable/provider switch leaked x=.4980 before/after upload; new module both x=0. Expanded regular and composited tests cover disable, provider, graph and hidden cycles (8/8), fresh face x=.4980 and blank=0, one held result/zero extra captures, zero early maps or blocking waits. Graph start/switch moved to worker; immutable capability query in settings. No-model Qt build and 39/39 catalog passed after unused-variable fix. Native teardown test before starts=2 ends=2 sidecar=1, after 2/2/0; final inactive source/filter and entity lifecycle pass. No forced cancellation of running model call, resource eviction, initial model-loading migration, hardware timing, cross-platform, live installation or push. Evidence /tmp/hs-epoch-*.log and /tmp/hs-teardown-*.log. Next #19 stdlib include cache (dependency-aware invalidation) or #18 translator inspection.

2026-11-28 tenth batch: ee3553c shared stdlib include cache. Preserve caller-specific guard and fresh nested include resolution; metadata reads cached text without caching mutable metadata. Native test baseline cold/warm parent/leaf each 2 opens; final 1/0, actual pixel and metadata changes on same-size edit with restored mtime, peer unchanged, missing hard failure and recreation, changed nested dependency/order, managed revision and eviction after 70 unique keys. Final Qt build, 39/39 shipped catalog, 12/12 stdlib loader modes including isolated Apply, private Builder compile feedback valid/invalid/stale passed. No shader asset changes. Windows uses uncached path, macOS stat branch unqualified, no automatic watcher, transactional multi-file snapshot, cold-miss coalescing, hardware or wall-clock benchmark, install/push. Evidence /tmp/hs-stdlib-cache-*.log. Next #18 single-pass GLSL translator, preserving comments/strings and native token behavior, or #20 aggregate VRAM admission.

2026-11-28 eleventh batch: f11f0d0 single-pass GLSL vocabulary normalization. Baseline failed seven lexical cases, then directive block-comment regression exposed another issue in first draft; final UBSan checks all pass. Synthetic 312000 bytes x20: 35.25→13.46 ms CPU; additional hash run 36.08→13.29 ms, matching FNV-1a fingerprint 4bfd01e52b70d3ad. Qt build, 39/39 shipped shaders, 12/12 stdlib loader, shared cache regression and private Builder valid/invalid/stale feedback pass. No full compiler/render latency benchmark, cross-platform qualification, install or push. Evidence /tmp/hs-translator-*.log. Next #20 aggregate VRAM admission, with per-instance and physical-allocation accounting.

2026-11-28 twelfth batch: 840b199 aggregate graph reservation. Native baseline admitted both full-size graphs; final 1 MiB test reserves 913924 bytes per full graph, rejects second filter with passthrough and source with transparent output; 424324 bytes at 50% each coexists. Growth rejection, teardown recovery (fixture drains deferred OBS UI refs and waits for destruction), graph-to-plain replacement, repeat create/destroy, injected second texrender begin failure and subsequent admission all pass. UBSan arithmetic including overflow; final Qt 39/39 catalog, 36/36 scale, 12/12 reset, local budget-scale, transient source/filter 4 physical targets and malformed schedules pass. Initial transient suite cleanup raced a temp directory writer after behavioral passes; isolated retries passed. Evidence /tmp/hs-aggregate-*.log. No actual device VRAM telemetry, general resource cap, cross-platform or nested-chain stress qualification, live install/push. Next #21 persistent named Looks (inspect existing preset system), or #28 telemetry.

2026-11-28 thirteenth batch: ad13da3 named Looks in Play. Source settings JSON version 1, exact shader path, unique names per shader, max 64 records/256 values/512 KiB; corrupt storage not overwritten. Real Qt/libobs fixture recall red64, undo153, source recreated from obs_save_source serialized settings recall64; duplicate, deletion and target isolation, prior PCM/modulation/variations/AB/in-place editor all pass. 39/39 catalog, npm settings and dock checks pass. Evidence /tmp/hs-named-look-*.log. This batch remains local; prior f58d524 pushed to origin/feature/source-render-graphs and installed in canonical user plugin path with Qt/no ONNX/LiteRT. Old conflicting hyperShaderFX binary preserved outside plugin search path; old scene collection backup made before migrating four exact path strings (two shader settings and matching private live paths). No normal OBS GUI launch, cross-platform or device GPU qualification. Next #22 timed/beat-quantized morphing; start from saved Looks and existing A/B endpoints.

2026-11-28 fourteenth batch: 656899d timed/next-beat native morph. Qt/libobs final stage actual midpoint red131 while base=.25 and zero OBS updates, endpoint red217/.85, undo/stop red64, external edit red102, wait without PCM, real periodic bass PCM launch packet142 after arm135, final217. Three-pass RGB graph 17 intermediate frames consistent, final204, stale revision/invalid native request nonmutating, completion + coalesced reset retires overlay. UBSan clock, final 39/39 catalog; settings/dock, native music-onset and zero per-render settings-getter regressions pass on pre-atomic refinement stage. Normal status poll atomic, start/stop/deadline fallback/final acknowledgement use graphics context. Evidence /tmp/hs-morph-*.log. No production GUI, hardware latency, cross-platform, bar/beat-duration scheduling, install or push. Next #23 multi-route modulation.

2026-11-28 fifteenth batch: ec7e828 multi-route modulation; legacy scalar primary plus seven extras across shader paths, exact-path filter and per-param route selection, shared data worker polls unique UUID once per cycle with independent age policy, nonblocking batched snapshot per draw. Native Qt/libobs two actual URL Source providers + oscillator RGB191/102/153, invalid provider independently falls back/recovery, serialized route count3, clear primary while surviving provider changes green255, final clear. Worker dedup counts3/3 with multiple age windows. PCM+oscillator same draw verified; stale PCM red64 while oscillator green153. Initial clear-primary fixture attempted unchanged provider config past freshness window (failed); explicit new boolean response and persisted route assertion pass. Qt build, 39/39 catalog, existing timed morph/named looks/PCM, settings/dock, static render cache and 60-draw zero settings access pass. Logs /tmp/hs-multi-*.log; native URL Source result /tmp/hs-data-binding.ysqtdt/result.log. No production GUI, actual multi-route Sight, cross-platform or hardware performance qualification. No new install/push. Next #25 live modulation slider overlay (#24 already addressed).

2026-11-28 sixteenth batch: 0a24e26 live slider telemetry. Up to 256 bounded float slots; exact native path/revision and generation; schema query under graphics only on form rebuild, one bounded seq-cst atomic snapshot attempt at 20 Hz while visible; 300 ms expiry, no render mutex/allocation/settings or GPU readback. Native Qt tests oscillator .75 with saved .25 and drag, zero polling updates, widget paint pixel comparison, expiry/recovery, stale generation and target isolation, actual timed morph intermediate and endpoint marker clearing. Two real URL Source providers + oscillator markers .75/.4/.6, independent fallback and selective clearing. Qt build, 39/39 catalog, graph 17 consistent intermediate draws, static render cache/dock/settings, 60 draws zero settings access passed. Red baseline missing marker; initial build fixed Qt slots macro name collision. Evidence /tmp/hs-overlay-*.log; provider /tmp/hs-data-binding.3LgImU/result.log. No production Colorway visual qualification or hardware/cross-platform profiling. Evaluated uniform, not a presentation-success timestamp; contended samples discarded. No install/push. Next #26 OBS websocket vendor API.

2026-11-28 seventeenth batch: b6fe0c3 optional Qt/frontend OBS WebSocket vendor API v1. Submit/GetResult/GetCapabilities, 32 pending incl eight active morphs, 128 retained results, 128KiB input/256KiB result cap, idle-stopped 25ms UI timer, no synchronous UI wait from vendor callback. Shared modulation storage editor with Play; native morph token/endpoint and stale base/identity guard, no vendor undo. ABI-header fixture red missing registration then all 23 operation/check cases pass incl worker callback while UI stopped, real pixel64→191→64→191 morph, route242, private filter UUID/parent isolation/removal, backpressure. Real separate OBS32.2 bundled obs-websocket CallVendorRequest with networking disabled, set/read .75, pending ticket cancelled on real scene collection switch and admission resumed, clean exit. Actual normal OBS PID1148129 untouched. Final Qt panel/data integration and 39/39 shader catalog pass. Logs /tmp/hs-vendor-*.log, actual host /tmp/hs-vendor-host.W2CN5K/host.log. No authenticated network-client test, Timeline UI wiring, Windows/macOS build or install/push. Next #27 per original ledger.

2026-11-28 eighteenth batch: 29c2f61 MIDI/OSC input bridge. Linux optional ALSA virtual input CC/note velocity and note-off, optional QtNetwork loopback-only UDP OSC /hypershader/0–127 normalized float/int0/1, explicit start/stop, 10ms shared bounded poll max64 events per transport/tick, idle timer stopped. Native atomic packed timestamp/value cache and per-route render sample, independent age fallback, full range mapping; no settings updates on input, no new render mutex. UBSan decoder/cache pass, native actual UDP/ALSA virtual sender red102/0/191, CC129, note255/off0, simultaneous red129 green204, independent stop green51, saved bases unchanged; actual Play binding/restore and vendor route state/validation. Final Qt panel, 39/39 catalog, zero settings reads over60 renders, settings/dock passed after updating stale verifier to shared route model. Disabled-backend syntax check passed (initial manual command had wrong pkg-config flags; corrected). Logs /tmp/hs-controller-*.log, final stage /tmp/hs-controller-refined-stage-path. No physical controller, MIDI learn, non-Linux MIDI, OSC bundles/arbitrary address/output, hardware latency qualification or install/push. Normal OBS untouched. Next #28 GPU/VRAM telemetry.

2026-11-28 controller interop follow-up: d91434d native HyperShader Control Bus driver12 for obs-midi-mg and OBS property automation. Inspected upstream e356a7d2044089fc2cd0c3ab8593560743b01bf5 source discovery and native float JSON/settings update; no upstream code copied or private ABI. Control-only non-video input, 16 held normalized controls per bus, 32 active UUID-keyed registry entries, atomic values and ownership-only sequence, writer mutex never on receiving render path. Explicit publication/enable/remove fallback; persisted UUID route and bus state; native worker JSON update, zero/held, two-bus isolation, off/on and obs_load_source restoration pass. Real isolated OBS32.2 scene add/discovery/no AV and clean exit pass. Qt picker/binding/live marker, MIDI/OSC vendor tests, real URL Source integration, 39/39 shader catalog, settings/dock and 60-draw zero settings-read regression pass. Logs /tmp/hs-mmg-*.log, host /tmp/hs-vendor-host.ZtxmTf/host.log; stage /tmp/hs-mmg-refined-stage-path. No actual obs-midi-mg binary or Advanced Scene Switcher action test, physical hardware, feedback, named-look hotkeys, non-Linux build or install/push. User OBS untouched. Next original #28 GPU/VRAM telemetry.

2026-11-28 telemetry batch: a94ef6a demand-driven native CPU/GPU and graph memory telemetry. Two-second reader lease, 250ms sample interval, 25ms poll throttle, one outstanding nested-safe GL timestamp pair, check BOTH results available before any result read, abandon after1s, release on lease expiration next render/effect swap/teardown. Existing libobs timer reads block on GL/D3D11; deliberately bypassed. Linux GLVND only, fallback CPU/graph, inclusive nested callback/GPU span not exclusive per-pass; no actual device VRAM claim. Atomic reservation mirrors independent of lease; per-instance and aggregate separately read. Native vendor Mesa software GL timestamp and CPU valid, strict GL fixture UBSan no premature result reads and timeout, Qt Play label, exact graph budget/resize 0→554884→0→554884, aggregate12, catalog39/39, 60 draws zero settings access, settings/dock pass. Logs /tmp/hs-telemetry-*.log, stage /tmp/hs-telemetry-final-stage-path. No physical GPU measurement, D3D11/Metal timer, device VRAM, adaptive scaling or install/push. Normal OBS unchanged. Next #29 before/after wipe.

2026-11-28 compare batch: 825ddaa runtime-only filter before/after wipe; 1.5s atomic packed request, UI 500ms renewal, no settings writes, original upstream vs raw/artist-composited output, left/right or top/bottom, endpoints, clear on hide/target/revision/bypass/expiry. Native compositor 3 lanes and 50% scale + opacity/blend passed, graph advances red3→36 behind full original, actual Qt hide/target cancellation pixels, existing 7 global compositor cases, 39 catalog, vendor+MIDI, settings/dock, 60-draw zero settings reads, pinned release candidate 138 data files. Logs /tmp/hs-wipe-*.log; stage /tmp/hs-wipe-ui-stage-path. Compare affects program, not preview-only; generators/transitions intentionally excluded. First-use lazy compositor compile/targets, alpha/HDR equivalence and physical GPU/cross-platform timing unqualified. No install/push. Next #30 per-instance hotkeys.

2026-11-28 hotkey batch: 460a381 four source-scoped named Look recall/morph pairs (private filters supported), exact saved path/name, duration and next beat. Qt manager independent of vendor, bounded queue32 / age1s / active8, weak source and compiled generation, idle-stopped 25ms UI timer, scene collection cancellation. Native worker recall/pixel morph/final persistence, next-beat waiting and recall cancel, private filter isolation/binding serialization, Qt assignment/clear/missing/reload, real OBS routed hotkey and pending collection cancellation, enable/disable all three kinds, history12, catalog39/39, MIDI/OSC/vendor, settings/dock, 60-draw zero settings access pass. Logs /tmp/hs-hotkey-*.log; actual host /tmp/hs-vendor-host.hCkSCO/host.log; stage /tmp/hs-hotkey-ui-stage-path. Qt Look hotkeys only; no physical controller/obs-midi-mg runtime or cross-platform qualification, no dedicated stop hotkey, assignment read at dispatch, recall no dock undo. No install/push. Next #31 tap tempo/BPM lock/phase nudge/half-double.

2026-11-28 hotkey closure: 818c1ed adds effect.morph_stop/effect.look_undo pair, native current-morph cancellation across owners, separate guarded one-entry hotkey undo per instance (32 max, revision/schema/after-value checked), Play Stop/Undo key Look, vendor StopMorph and explicit writes cancel active native morph. Native red→green stop/undo pixels, stale edit preservation, vendor cross-owner stop, actual Qt mid=147/stop restores153, hotkey undo, stale disable, full previous morph tests (fixed acknowledged DONE status bit). Final Qt and vendor pass; logs /tmp/hs-hotkey-closure-*.log; staged /tmp/hs-hotkey-closure-final-stage-path. No physical hardware or cross-platform qualification, no install/push. Next #31.

2026-11-28 tempo batch: 1fe0ba9 graphics-owned monotonic manual grid and adjusted Auto via worker eight-beat phase and fresh PCM timestamp, default Auto legacy unchanged. 30–240 base BPM, half/normal/double, ±16 sixteenth-beat phase, median last5 tap intervals, debounce250ms/reset2s; native tap/status, Play UI, native Tempo Grid properties; settings publish cached, no new render mutex/alloc/FFT/settings reads. Manual timing uniforms and @audio aliases plus next-beat morph (no PCM); true onset/level/beat impulse unchanged. UBSan clock, native pixels rate and phase shift .536, tap119.983, manual next-beat, actual PCM normal/half/double/stale, actual Qt restored controls/tap-after-Auto, fixed deferred settings tap and stale morph Stop, existing music onset, vendor+MIDI/OSC, 39/39 catalog, zero settings reads, settings/dock all pass final stage. Logs /tmp/hs-tempo-qualified-*.log, stage /tmp/hs-tempo-qualified-stage-path. Per-instance not shared/external MIDI clock, no dedicated tap/phase hotkeys or sample-accurate scheduling; physical hardware/non-Linux/non-Qt build unqualified. No install/push. Next #32 trigger-locked scope.

2026-11-28 scope batch: 40e5694 adds opt-in instance waveform trigger to the existing PCM row, default FFT-sized free-running encoding unchanged. Worker chronological 16384-sample history, search bounded8192, newest eligible crossing with centered pre/post samples, fractional interpolation, rising/falling, level±95%, hysteresis1–20%, samples256/512/1024/2048/4096, fallback latest or neutral; config revision/route epoch/freshness250ms, atomic rendered status. Existing FFT row, capture and render lock unchanged. ASan/UBSan unit red→green, actual 440Hz native free span122.7px→locked0.0px 24/24, slope±77.8px, threshold/window/fallback/stale/relock, selected source removal→neutral/replacement→lock, full actual Qt Play and non-Qt build/probe pass. Repaired stale exactly-three-source tests in scope/orbit/strata to assert the three render IDs plus Control Bus; all pass. Music/tempo, settings/dock, 60-draw zero settings reads, catalog39/39 pass. Logs /tmp/hs-scope-final-*.log, /tmp/hs-scope-route.log, /tmp/hs-scope-headless-probe.log; stages /tmp/hs-scope-final-stage-path and /tmp/hs-scope-headless-stage-path. Mono R8 visual scope, no holdoff/single-shot/anti-alias/discontinuity reconstruction; non-Linux and physical GPU unqualified. No install/push. Next #33 stereo analysis/Lissajous.
