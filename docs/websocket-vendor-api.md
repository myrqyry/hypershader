# HyperShader WebSocket vendor API v1

HyperShader optionally registers the vendor name **hypershader** with
OBS's bundled obs-websocket module at module post-load. This uses OBS's
existing CallVendorRequest interface, transport, authentication and
configuration. HyperShader does not open a listener, enable the OBS server,
change authentication, or introduce another network dependency.

The integration is enabled by default in Qt/frontend builds with the
obs-websocket-api.h SDK header available. Disable it with
-DENABLE_WEBSOCKET_VENDOR=OFF. A missing SDK header or missing runtime
provider leaves the ordinary shader framework working without the vendor.

## Request envelope

Use OBS WebSocket v5 CallVendorRequest (or the in-process
obs_websocket_call_request API). First call GetCapabilities using the
vendor envelope:

    {
      "vendorName": "hypershader",
      "requestType": "GetCapabilities",
      "requestData": {}
    }

OBS's outer request status describes dispatch; the vendor's nested
responseData contains the application result. GetCapabilities returns
apiVersion, operations (objects with an operation field), maxPending,
retainedResults, maxRequestBytes and maxResultBytes.

All operations other than capability/result retrieval are submitted with
requestType Submit. For discovery:

    {
      "vendorName": "hypershader",
      "requestType": "Submit",
      "requestData": {"operation": "ListInstances"}
    }

An accepted responseData is {"ok":true,"ticket":"1","done":false}.
The ticket is opaque and valid for this running module only. Read the
result with:

    {
      "vendorName": "hypershader",
      "requestType": "GetResult",
      "requestData": {"ticket": "1"}
    }

Poll without blocking the OBS UI thread (e.g. every 100 ms). While pending,
done is false and state is queued, waiting or running; active morphs also
report progress from zero to one. When done is true, ok indicates success
or failure. An error contains a machine-readable error code. The outer
OBS request may succeed even when the nested operation fails. Do not
assume that an accepted ticket or successful outer request is an executed
operation.

ListInstances returns instances (up to 256, with truncated if more) with
sourceUuid, name, kind, shaderPath, revision, ready and enabled.
GetState takes sourceUuid and returns the same identity, bounded controls
(key/min/max/step/value), named Looks, modulation routes, looksValid and
native rendering/audio status. Values are saved base values, not the
per-frame effective modulation overlay. Read the state before issuing a
mutation, and refresh it when the shader changes.

## Mutations

Every mutation requires the exact sourceUuid, shaderPath and revision from
the current compiled ready instance. Display names are never used for
target selection. Filters are addressable by UUID, including private
attached filters. Stale revisions and removed instances are rejected.

Example Submit requestData (replace identity and parameter with values
returned by GetState):

    {
      "operation": "SetControls",
      "sourceUuid": "00000000-0000-0000-0000-000000000000",
      "shaderPath": "shaders/root/example.effect",
      "revision": 1,
      "values": {"param_amount": 0.75}
    }

| Operation | Additional requestData | Behavior |
| --- | --- | --- |
| SetControls | values object | All keys must be eligible bounded float sliders; finite values must be in bounds. All are validated before one settings update. |
| SaveLook | name | Save the current bounded base controls, rejecting duplicates and invalid storage. |
| RecallLook | name | Recall the compatible saved controls. |
| DeleteLook | name | Delete the named Look for this shader. |
| MorphLooks | name, seconds, optional fromLook, optional nextBeat | Animate from the current saved base (or named origin) to the named destination. Duration 0.1–60 seconds, optional next confident onset. Ticket completes after endpoint settings update. |
| StopMorph | none | Stop the active native morph on this exact target regardless of owner; a pending vendor morph ticket completes with morph_cancelled. |
| SetModulation | key, driver, optional depth/hz/providerUuid/ageMs | Edit one route using the same storage as Play. Driver 0 clears the route. |
| ResetHistory | none | Queue a native source/filter history reset for a later render. Transitions are unsupported. |
| SetEnabled | enabled boolean | Enable/bypass the targeted OBS instance. |

SetModulation driver IDs: 0 off, 1 oscillator, 2 audio level, 3 audio
bass, 4 audio kick, 5 audio beat, 6 Sight motion, 7 Sight pinch,
8 URL Source value, 9 MIDI CC, 10 MIDI note velocity, 11 OSC value, 12 OBS Control Bus, 13 Sight expression, 14 Sight neural tensor. Optional depth is 0–1 (default .25), oscillator hz
is .01–10 (default .5). Data driver requires an existing URL Source UUID,
ageMs is an integer 100–60000 (default 5000). Audio and Sight capture
remain explicitly configured by the user. Data-provider sharing must be
enabled in URL Source; missing/expired data retains the saved base.
Controller routes require number (0–127), and MIDI also requires channel
(1–16); optional ageMs uses the same bounds. Controller values map to
the full parameter range. Open the transport explicitly in Play; the
API cannot start a listener. See [controller bridge](controller-bridge.md).\nDriver 12 instead requires providerUuid of a native Control Bus source\nand number 0–15. Its normalized value is held (ageMs and channel are\nunused). See [OBS Control Bus](control-bus.md).

Morphs reuse the native render-time clock, endpoint bounds, and onset
detection. They are cancelled on target/revision/base changes, disable,
explicit stop, or scene collection change. A competing native/dock morph
can supersede the token; the old ticket fails instead of writing its
endpoint. No UI undo entry is created for vendor commands. Beat alignment
is onset-based, not sample-accurate/bar-quantized.

## Scheduling and limits

Requests are limited to 128 KiB of serialized requestData, 32 outstanding
tickets (including up to eight active morphs), and 128 completed retained
results of at most 256 KiB each. Oldest completed results are evicted;
pending results are not. One command is handled per 25 ms UI timer tick.
The timer stops when idle, and the WebSocket callback never synchronously
waits for the UI or graphics thread. Native start/stop/final morph
operations may use the existing graphics synchronization boundary.
Collection changes cancel queued/active work before loading a new
collection. Shutdown unregisters the request callbacks before provider
teardown. Result success means a settings/procedure operation succeeded,
not that a particular video frame was presented; ResetHistory explicitly
reports queued_for_render.

This is an operation allowlist, not arbitrary OBS settings or filesystem
access. No shader upload, arbitrary code execution, routing/source
creation, or provider network configuration is exposed. Remote access
uses the existing OBS server's permissions and authentication.

## Verification

Linux Qt/frontend build, OBS 32.2.0, native libobs/OpenGL:

    bash scripts/verify-vendor-api.sh MODULE DATA
    bash scripts/verify-vendor-host.sh MODULE DATA

The first test uses the actual OBS vendor ABI header and a registration
fixture, calls Submit from a separate thread while the UI event loop is
not pumping, and checks real rendered pixels, source settings,
multi-control validation, named Looks, morph completion/cancellation,
routes, private filter UUID selection/removal, and queue backpressure.
The second test loads the real bundled obs-websocket module in an isolated
OBS desktop instance with its network server disabled. It exercises the
actual CallVendorRequest wrapper, parameter mutation/readback, pending
ticket cancellation at a real scene collection switch, resumed admission,
and clean host exit. The normal OBS installation/configuration is untouched.

No authenticated network-client connection, cross-platform build, or
Timeline-specific action widget has been qualified by these tests.
Timeline already uses CallVendorRequest for other integrations; a
HyperShader-specific macro action can use the same envelope and ticket
contract.

GetState includes a telemetry object with independently sampled CPU/GPU durations, validity flags, graph reservation and aggregate budget bytes, render scale, and graph rejection. See [render telemetry](render-telemetry.md) for units and scope.

Driver 13 uses the stable named-expression slot number 0–51 (see [Sight expression drivers](sight-expression-drivers.md)), with additive depth and the instance’s explicitly configured Sight face channel. It does not require a controller or data-provider UUID.

Driver 14 uses a neural source UUID: MLVC decoder channel 1–6 and number 0–99, or diffusion processor/denoiser channel 7 and number 0–7; see [Sight neural tensor modulation](neural-tensor-drivers.md).
