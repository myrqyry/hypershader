# Subject velocity and scale delta

Configure Sight Subject Cutout in analysis-only matte view upstream of
a HyperShader filter on the same source. Enable Use Sight shared
snapshots. The existing source-local topology checks reject ambiguous
producers and intervening transforms.

Declare any of these native shader uniforms to request motion:

| Uniform | Type | Meaning |
| --- | --- | --- |
| hs_sight_subject_velocity | float2 | Change in normalized foreground centroid per second; +x right, +y down |
| hs_sight_subject_scale_delta | float | Change per second in sqrt(foreground coverage) |
| hs_sight_subject_motion_valid | float | 1 for two comparable fresh measurements, otherwise 0 |

Scale is a linear-size proxy: a square covering 4% of the image has
scale .2; at 9% it has scale .3. The signed difference is divided by
the actual capture interval in seconds. Positive means growing apparent
foreground size, negative shrinking. This does not estimate 3D velocity,
distance, identity or physical depth. The centroid is the union of
foreground pixels (R8 >=128), so occlusions, poses, camera movement
or multiple subjects can change these measurements.

An optional timed matte read on the existing provider returns the
original capture timestamp, stream instance token and model generation
with the same mask publication. Older Sight builds still supply their
existing matte and subject statistics; the new derivative signals
remain zero and invalid rather than guessing the capture interval.

The first nonempty sample seeds history. A second distinct sample from
the same producer/generation and geometry is required. Capture intervals
outside 10–750 ms, backward sequence/time, resolution changes, empty
foreground, unavailable reads, disabled/inactive workload or effect
replacement reset or reseed the baseline. A duplicate valid sequence
holds the last derivative while the provider remains fresh; it does
not integrate again or divide by render cadence. Provider freshness
is 750 ms from capture, and a missing consumer tick clears the
published render state after 250 ms. A temporary failed nonblocking
provider read conservatively clears history. A stationary valid sample
produces zero; zero with invalid flag means no comparable measurement.

The existing compact mask scan and texture upload are reused; motion
does not request another model, mask copy or GPU readback. The bounded
tick-owned derivative is published with atomic generation and sequence,
and one render snapshot is rebound for all graph passes. No new
render-side lock or settings read.

Native test: centroid shift (+.10,-.05), sqrt coverage .20 -> .30
over .2 seconds produces (+.5,-.25) UV/s and +.5 scale/s. Filter and
multi-buffer graph, duplicate no-copy, stationary, generation reset,
empty/lost/reacquired, disable and legacy provider pass. Real U2NetP
on a translated and reduced portrait produced positive horizontal
and negative scale derivatives, with timed no-copy and producer removal
verified. This is not live-camera or cross-platform qualification.
