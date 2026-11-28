# Sight gesture events

Set up Live Latent Lab Sight's Hands & gestures producer, turn on
Use Sight shared snapshots in the HyperShader instance and select the
producer's hand channel. A Holistic hand channel can supply pinch, but
does not invent classified gestures when the producer has no classifier.

Effects can opt in by declaring the following native uniforms (not
automatically declared by the standard shader include):

| Uniform | Type | Meaning |
| --- | --- | --- |
| hs_sight_gesture_active | int | Bit mask of currently held gestures |
| hs_sight_gesture_entered | int | Bit mask of recently confirmed starts |
| hs_sight_gesture_released | int | Bit mask of recently confirmed ends |
| hs_sight_gesture_valid | float | 1 for recent compatible hand-channel snapshot; 0 otherwise |

Bits aggregate both hands: 1 Closed_Fist, 2 Open_Palm, 4 Pointing_Up,
8 Thumb_Down, 16 Thumb_Up, 32 Victory, 64 ILoveYou, 128 pinch.
Aggregation is deliberately independent of hand slot ordering. The raw
per-hand gesture code and pinch uniforms keep their previous meaning.
A consumer wanting per-hand identity should not infer it from the mask.

Classified gestures use confidence >= .65 to enter, >= .45 to remain
active. Pinch uses >= .75 to enter, >= .55 to remain active. Nonfinite
or out-of-range values are rejected. Two distinct consecutive
provider publications must agree on a change; repeated reads of a
single sequence cannot confirm it. The initial valid result seeds the
held state without firing an event. Fresh no-detection publications
count as neutral observations. Provider loss, non-hand topology,
channel/effect replacement, disabled or inactive workload invalidate
the event state without manufacturing releases. Reacquisition seeds
a new baseline. No model is started by this consumer.

Entered/released are approximately 120 ms pulses evaluated by the
video tick, not queued actions or single-frame impulses. The opposite
event for the same bit cancels its previous pulse. For a persistent
simulation, detect a rising edge of the pulse in your own history if
you require a single action rather than an accent lasting several frames.
Very short gestures between provider publications can be missed.
The existing provider read uses 750 ms maximum age; the packed
publication also expires if no consumer tick has occurred for 250 ms.

For example, an ordinary effect can use a held thumbs-up for a glow
and the entered bit for a separate burst:

    uniform int hs_sight_gesture_active;
    uniform int hs_sight_gesture_entered;
    uniform float hs_sight_gesture_valid;
    // In the effect's pixel function:
    float thumbs = hs_sight_gesture_valid * fmod(floor(float(hs_sight_gesture_active)/16.0),2.0);
    float burst = hs_sight_gesture_valid * fmod(floor(float(hs_sight_gesture_entered)/16.0),2.0);

The arithmetic mask extraction avoids requiring bitwise shader syntax.
The tick owns the bounded event state and publishes masks plus request
generation atomically. Rendering snapshots the publication once and
rebinds the same values for all graph techniques. There is no added
inference, snapshot read, graphics lock or GPU readback. This is a
shader input API, not an OBS-wide gesture-to-hotkey system.

Qualification: UBSan unit checks for distinct sequence confirmation,
hysteresis, hand-slot reordering, malformed scores/labels, sequence
reset, no detection and loss; native OBS source/filter/graph pixel
checks with controlled v1 provider snapshots; actual installed Sight
module inventory/discovery and a real Gesture Recognizer fixture
(blank -> official thumbs-up image -> blank -> removed producer)
using the existing local model and runtime. No camera, Windows/macOS
or physical GPU performance qualification is implied.
