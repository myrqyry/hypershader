# Sight expression modulation

In Sight, configure a Face tracker that publishes blendshape coefficients to
a named channel. In HyperShader, enable Use Sight shared snapshots and
select that face channel. In Play > Modulation, select a float parameter,
choose Sight · expression, choose a named expression, set Depth and Bind.
The same instance can have up to eight independent routes, including other
drivers. A valid expression score contributes depth * score * parameter
range to the saved (or morphing) base, clamped to parameter bounds. A
missing or stale score returns to the base; a valid zero has no offset.

All 52 standard named coefficients are offered in the fixed order defined
in src/interop/sight_expression_v1.h. The newly added driver ID is 13.
SetModulation takes number 0–51, depth 0–1; providerUuid, MIDI channel,
ageMs and oscillator hz are not used by this driver. The configured Sight
channel determines the provider; nothing automatically enables tracking.
Saved route IDs and numeric slots are stable. Existing driver IDs remain
unchanged. This interface is for native scalar modulation; the preexisting
raw positional blendshape texture remains available to shader authors.

The optional sight_tracking_read_named_v1 procedure requires a Sight build
with the named-expression extension. It returns the original tracking
snapshot and named coefficients from one bus read. A legacy provider
continues to supply ordinary tracking, but its unnamed positional
coefficients are not guessed. A validity mask distinguishes missing from
valid zero. Wrong version, size, sequence, topology or invalid score is
rejected. Tracking loss, channel change and inactive state clear the
modulation. Existing provider freshness is 750 ms; the additional local
publication expires after 250 ms without a consumer tick.

Demand is cached from modulation routes. The tick publishes bounded
quantized values with a request generation and atomic sequence; rendering
reads only requested slots and rejects overlapping or stale publications.
Every graph pass uses the same evaluated control. No additional model,
provider snapshot read, GPU readback or render lock is added.

Qualification: independent source/filter/graph routes with conflicting
raw positional values, zero/missing/mismatched/stale/channel switch and
older receiver fallback; real Sight face model returned 52 names, selected
mouthSmileLeft score .957, rendered value 147/255 as expected for a .1
base and .5 depth; producer removal restored base. Play route selector
and persistence verified. The new provider and consumer must both be
installed to use named expressions. No live-camera or physical GPU
performance/cross-platform qualification is implied.
