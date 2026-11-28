# Render and graph-memory telemetry

The Play dock displays sampled CPU/GPU milliseconds, internal render
scale, this instance's graph reservation, the process-wide graph pool
reservation and aggregate limit, and local/aggregate budget rejection.
The native hypershader_render_telemetry procedure and WebSocket
GetState telemetry object expose the same values.

## Timing semantics

CPU time is the inclusive sampled render callback wall-clock span,
including nested upstream captures, submission overhead, and any
driver work on that path. GPU time is the elapsed span between two
GPU timestamps, including nested GPU work and intervening gaps; it is
not exclusive shader execution time, utilization, or per-pass time.
CPU and GPU samples have independent timestamps and are not guaranteed
to represent the same frame. Both become invalid after one second or
when the instance is disabled. The UI uses an em dash for unavailable
samples, and the vendor API omits the corresponding ms field.

Reading telemetry renews a two-second sampling lease. The graphics
owner samples at most once per 250 ms, with at most one outstanding
GPU query pair per instance. Polling is throttled to 25 ms and occurs
only during a render with an active lease. Linux desktop OpenGL builds
with the existing optional GLVND integration use nested-safe
GL_TIMESTAMP pairs. Both query results must report available before
either result is retrieved. An outstanding pair expires after one
second without waiting; queries are released on the next render
after lease expiration, effect replacement, or teardown. No GPU wait,
glFinish, synchronous readback, or gs_timer_get_data call is used.
Other backends retain CPU and graph telemetry; GPU timing is unavailable.
No GPU measurement is claimed from CPU timing.

## Memory semantics

Graph reserved bytes are the logical texture payload reserved by the
existing graph admission controller, not device-wide VRAM occupancy
or an exact measurement of allocated memory. Reservations include the
graph's planned full-size and scaled surfaces, persistent history,
aliased transient physical owners, and transparent pixel. They exclude
non-graph textures, models, driver padding/overhead, and other OBS
resources. Inactive graph allocations can remain reserved. Publication
occurs at reservation and release, independent of any timing consumer.
Per-instance and aggregate fields are separately atomic and can reflect
adjacent updates during concurrent reads.

graphRejection: 0 = no recent graph budget rejection, 1 = instance
limit or invalid size calculation, 2 = aggregate limit. Graph rejection
is not a general shader error flag.

## Vendor API

GetState telemetry: cpuValid, gpuValid, optional cpuMs/gpuMs,
graphReservedBytes, graphTotalBytes, graphBudgetBytes (aggregate
limit), renderScale (percent), graphRejection.

## Verification

- Deterministic GL API fixture proves no result retrieval before both
  timestamp results are ready and no retrieval on timeout.
- Native Linux libobs/OpenGL fixture observes a real completed timestamp
  pair and CPU sample through the vendor API (Mesa software renderer).
- Actual Qt Play dock displays the telemetry.
- Real graph budget/resize regression verifies 0 → 554884 → 0 →
  554884 logical bytes, correct rejection flags and aggregate reservation.
- Existing 12-case aggregate reservation and 39-effect catalog pass.
- No-backend GPU timing translation unit passes strict syntax check.
- Existing 60-render settings probe continues to report zero settings
  accesses.

No physical GPU performance measurements, Windows D3D11/macOS Metal
GPU timer implementations, device-wide VRAM query, per-pass profiler,
or adaptive render-scale policy are qualified by this change.
