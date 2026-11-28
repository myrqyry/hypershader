# MIDI and OSC controller inputs

The Play dock's modulation editor supports three additional driver IDs:

- 9: MIDI CC (channel 1–16, controller 0–127).
- 10: MIDI note velocity (channel 1–16, note 0–127). Note-off and
  note-on with zero velocity both drive the normalized value to zero.
- 11: OSC normalized value (slot 0–127).

Select an eligible bounded float parameter, choose a driver, set the
channel/number (OSC only needs the slot), choose maximum age, and Bind.
These routes are persisted in OBS source settings, share the eight-route
limit, and preserve the existing legacy primary route and extra records.
Channel is displayed and accepted by the vendor API as 1–16; the internal
MIDI channel is 0–15. The value maps linearly over the declared parameter
range, not an additive depth offset. The saved slider remains unchanged.
No fresh value, expiry, or stopping the transport returns to the base.
The max-age range is 100–60000 ms, default 5000 ms: a controller that
sends only when moved will expire after this interval.

## Start and connect

The inputs are process-wide, explicitly started/stopped from the Play
dock (select a MIDI/OSC driver to show the bridge controls). Neither is
automatically opened when OBS starts or when a saved route is loaded.
The bridges are optional, built only for Qt configurations with their
respective dependencies available. Disable them with
-DENABLE_CONTROLLER_BRIDGE=OFF. Missing dependencies disable the
corresponding transport, without breaking shader rendering.

### MIDI

On Linux with ALSA sequencer support, click Start MIDI. A virtual
HyperShader MIDI / Control input port appears. Connect your controller
or DAW to it using the OS MIDI routing interface (for example aconnect).
The UI displays the client:port. Connect only the desired senders:
messages from connected sources share the channel/number namespace.
CCs and note velocity are 7-bit inputs. No automatic device connection,
device discovery/learn, pitch bend, MIDI clock, 14-bit CC, or MIDI output
is included yet. Windows/macOS native MIDI transport is not implemented.

### OSC

Choose a free port (default 9001), click Start OSC, and send standard OSC
messages over UDP to 127.0.0.1 at that port. The listener is loopback-only
and uses an exclusive bind, so it does not create a LAN-facing service.
Only exact addresses /hypershader/0 through /hypershader/127 are accepted,
with one float32 argument in [0,1], or int32 zero/one. Malformed, oversized,
out-of-range and non-finite messages are ignored. Bundles, arbitrary
address mapping, outbound OSC, and remote network listeners are not
included. Local apps can send values while the bridge is enabled.

## Runtime

One shared Qt timer polls nonblocking ALSA and UDP at 10 ms, handling
at most 64 events per active transport per tick. The timer stops when
both are inactive. The bounded atomic cache stores the latest normalized
16-bit value and its monotonic millisecond timestamp in a single word,
with distinct MIDI CC, MIDI note and OSC slots. No packet parsing,
network/device operation, settings read/write or new mutex occurs on the
render path. A render samples each configured controller route once
before graph passes. Input shutdown clears its cached slots. Input
listeners are runtime state, not automatically persisted with a scene.

The vendor SetModulation operation accepts these driver IDs and number,
channel (MIDI only, 1–16) and optional ageMs. GetState returns channel
and number with route information. Vendor calls can configure routes
but cannot open a listener or connect a physical device.

## Verification (Linux)

- UBSan standalone cache/OSC decoder test (zero, expiry, malformed packet,
  channels, bounds and clear).
- Real libobs/Qt probe with a locally bound UDP socket and a separate
  ALSA sequencer sender; no physical MIDI controller was used.
- Actual shader pixel changes for OSC .4 (red 102), zero, expiry; MIDI
  CC 64 (red 129), note velocity 127 (red 255), note-off (red 0).
- Simultaneous MIDI/OSC routes in one draw (red 129, green 204), saved
  bases remain .75/.2, stopping OSC alone restores green 51.
- Actual Play dock binding/rebuild restores channel, CC, age; OSC hides
  irrelevant channel control. Invalid MIDI channel rejected by vendor.
- Full native Play dock tests, 39 shipped shader probes and settings
  contract; render settings probe still zero reads over 60 draws.
- No-backend controller translation unit passes warning-as-error syntax
  check. Cross-platform builds, physical devices and production latency
  profiling are not qualified.

Run the standalone and native tests:

    g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=undefined -Isrc scripts/test-controller-signals.cpp src/interop/controller_signals.cpp -o /tmp/hs-controller-test
    /tmp/hs-controller-test
    HS_TEST_CONTROLLERS=1 bash scripts/verify-vendor-api.sh MODULE DATA
\nFor controllers managed by obs-midi-mg or another OBS automation plugin,\nprefer the [OBS Control Bus](control-bus.md) when direct hardware access\nwould conflict. It is independent of the standalone transport and holds\nits last value until disabled or removed.\n