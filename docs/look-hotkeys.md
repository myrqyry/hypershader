# Per-instance Look hotkeys

In Play, save a named Look, select it, choose a key slot (1–4), set
Duration and Next beat as desired, and click Assign Look. Each instance
owns four stable slot assignments, each bound to an exact shader path
and named Look. Reassigning a slot does not change its OBS hotkey
binding. Clear removes the assignment, not the keyboard binding.
Missing Looks or a different shader make the slot inert. Recreating
the same named Look on the same shader can restore the assignment.

In OBS Settings → Hotkeys, find the shader instance and bind
HyperShader: Recall Look slot N and HyperShader: Morph to Look slot N.
The native IDs are effect.look_N_recall and effect.look_N_morph.
They are source-scoped OBS pairs (also usable by private attached
filters); the pair suppresses the other action while one is held.
OBS stores key bindings in the instance's ordinary hotkey data.
The slot assignment itself is saved in source settings:
perf_hotkey_N_shader, perf_hotkey_N_look, perf_hotkey_N_seconds,
perf_hotkey_N_beat. Each slot holds one assignment across shaders.

Recall immediately sets compatible bounded artist controls, while
Morph starts from the saved current values and uses the native timed
morph engine, optionally waiting for the next confident beat. A new
valid slot action cancels a hotkey-owned morph on that instance.
Morph completion checks identity, schema and unchanged initial base
values before saving the endpoint. Existing Play and vendor morphs
use separate owners and the same native token; a new morph supersedes
the previous token. A dedicated native Stop morph (effect.morph_stop) action cancels the
currently active native morph regardless of which owner started it.
The Play Stop button and vendor StopMorph share the same cancellation
boundary. Explicit recall and control writes cancel active morphs
before applying new base values. A completed hotkey recall or morph
records one runtime-only undo entry, accessible from Undo key Look in
Play or effect.look_undo. Undo checks exact instance, shader revision,
compatible schema and unchanged after-values, and refuses to overwrite
a subsequent control edit. This history is separate from Play's ordinary
Undo, bounded to 32 instances, and not persisted. Stop/undo are an OBS
source hotkey pair. Existing native
enable/disable (all shader kinds) and history reset/cancel (sources
and filters) remain available.

The hotkey callback captures an exact weak source identity, compiled
generation, slot and action; it queues a bounded request with no
graphics lock or source settings update. A Qt UI timer consumes at
most one event per 25 ms and stops when idle. The queue holds 32
events; events expire after one second, and at most eight hotkey-owned
morphs run at once. Busy, stale, disabled, deleted and unassigned
actions fail closed. Assignment is resolved at dispatch time, not
captured in the callback. A brief UI mutex protects queue admission;
the renderer does not access it. On frontend scene collection change
or exit, queued events are discarded and owned morphs canceled.

Named Look hotkeys require the Qt build, but not obs-websocket or
obs-midi-mg. Native enable/disable and history-reset pairs do not
require Qt. External MIDI/automation tools that trigger these OBS
hotkeys can use the same IDs without a second device connection.
No physical MIDI controller or obs-midi-mg runtime was tested here.

Qualification: native worker-thread routed hotkey recall, timed
intermediate and persisted final pixels, next-beat wait and recall
cancellation; private filter isolation and OBS binding serialization;
actual Qt slot assignment/clear/missing/reload; isolated actual OBS
host hotkey recall and pending hotkey cancellation on scene
collection switch. Existing controller/vendor, history reset,
render-settings, Play and catalog regressions pass. No new global
hotkeys, arbitrary dynamic per-Look IDs, or cross-platform qualification in this batch.

Follow-up qualification: hotkey stop during an actual rendered morph, recall and morph undo, stale undo after external edits, Play Stop and Undo key Look, vendor StopMorph against a hotkey-owned run, and full existing Play regressions pass.
