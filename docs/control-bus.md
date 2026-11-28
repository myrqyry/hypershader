# OBS Control Bus and obs-midi-mg interoperability

HyperShader registers the native input source **HyperShader Control Bus**
(hypershader_control_bus). This is a control-only source: it produces
neither video nor audio, opens no device or socket, and does not need
Qt, the vendor API, or a separate controller runtime. A source can be
added to a scene like other OBS sources. It exposes sixteen ordinary
float properties, Control 01–16 (value_01–value_16), with a normalized
0–1 range and 0.001 step, plus Publish control values (bus_active).

## obs-midi-mg

Use [obs-midi-mg](https://github.com/nhielost/obs-midi-mg) to manage the
physical controller. In OBS, add a HyperShader Control Bus source and
give it a descriptive name. In obs-midi-mg, choose a Custom Source
Settings action targeting that source, and map the desired MIDI input
to Control 01–16; leave unrelated properties ignored. On the receiving
shader's Play dock, choose a parameter, driver OBS · Control Bus, the
named source, and the control number (1–16), then Bind.

A single bus control can drive multiple shader instances or parameters.
Each maps the normalized value over its own bounded float range.
There is no need to enable the standalone MIDI or OSC bridge.
Existing direct native shader property mappings and source/filter
history-reset hotkeys remain available.

The upstream compatibility boundary was inspected at obs-midi-mg
commit e356a7d2044089fc2cd0c3ab8593560743b01bf5:
[MMGActionSourcesCustom and source enumeration](https://github.com/nhielost/obs-midi-mg/blob/e356a7d2044089fc2cd0c3ab8593560743b01bf5/src/actions/mmg-action-sources.cpp)
select public OBS input sources with nonzero output flags by UUID, and
[MMGOBSObject](https://github.com/nhielost/obs-midi-mg/blob/e356a7d2044089fc2cd0c3ab8593560743b01bf5/src/mmg-obs-object.cpp)
maps ordinary float properties, serializes current settings, and invokes
obs_source_update. Control Bus implements that standard boundary without
copying upstream code, depending on an upstream private ABI, or requiring
a fork. Advanced Scene Switcher or any OBS settings controller can use
the same native property boundary; their specific action configuration
and feedback behavior have not been independently exercised here.

## Value and lifetime semantics

Bus values are saved source settings, with a default of zero. When a
route is first bound to an active bus, its current value controls the
shader immediately. Values stay at their last position (no age timeout).
Turning off Publish control values, disabling the OBS source, removing
the source, or losing its exact UUID makes the receiving shader return
to its saved base. Re-enabling restores the current bus settings.
Scene-item visibility alone does not disable the bus. The source is
control-only, so it can remain useful when not visible. Source names
are for discovery only; route identity is the saved source UUID.

The bounded process-wide registry holds up to 32 active buses, each
with 16 independent normalized 16-bit values. An unavailable registry
slot or duplicate UUID fails closed and retries on the next update;
inactive buses release their slot. The native update callback reads
only the small bus settings and publishes changed atomic values; writer
serialization is outside the receiving render path. The identity
sequence guard covers attach/detach, not ordinary knob movement.
Render-side lookup is bounded to 32 entries per requested route and
does not allocate, look up OBS settings, acquire a mutex, invoke a
provider callback, or touch GPU resources. Each control is independently
atomic, not an all-controls transactional snapshot. The existing
per-instance eight-route limit still applies. Live slider markers show
the evaluated value, and the saved artist controls are unchanged.

The vendor SetModulation operation accepts driver 12, providerUuid
(the control-bus source UUID), and number 0–15 (UI labels 1–16).
Channel is not used, and ageMs has no effect on held bus values.

## Verification and limits

The real OBS 32.2 host test verifies that the native source can be
added as a scene item, meets obs-midi-mg's discovery predicate,
produces neither audio nor video, and exits cleanly.
The native libobs fixture reproduces obs-midi-mg's public
JSON/settings-update boundary from a separate thread and checks real
shader pixels, held values beyond a 100 ms route age, explicit zero,
saved base preservation, disable/enable, two-provider isolation,
publication off/on, remove/fallback, serialized source reload under
the original UUID, and route clearing. The actual Qt Play test covers
discovery, binding, hidden transport-specific controls, rendered value,
live indicator and picker restoration. The original MIDI and OSC
transport tests remain independent.

    HS_TEST_CONTROLLERS=1 bash scripts/verify-vendor-api.sh MODULE DATA
    bash scripts/verify-performance-panel.sh MODULE DATA
    bash scripts/verify-vendor-host.sh MODULE DATA

This qualifies the OBS interface used by obs-midi-mg, not a complete
test of obs-midi-mg's own runtime. No upstream plugin binary has been
installed or loaded for this test. Physical hardware, motorized-fader
feedback, named Look/morph-specific hotkeys, Windows/macOS builds,
and integration with other HyperShader ecosystem plugins remain
unqualified or unimplemented. Direct MIDI forwarding to the standalone
Linux virtual port remains an optional alternative.

For discrete controller buttons, the [per-instance Look hotkeys](look-hotkeys.md)
offer stable native recall/morph slot actions in addition to the
continuous Control Bus. No additional MIDI listener is needed.
