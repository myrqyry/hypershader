# Output Change Limit

Global Overrides (native properties and Play) includes Output Change
Limit, default 0 (off). Values 0.5–10 request a maximum normalized
channel change per second, at the final SDR shader output. Lower values
soften abrupt changes more strongly, but can cause visible motion trails
and slow opacity changes. It is not a photosensitivity safety filter,
flash-frequency detector, luminance threshold, or guarantee of safe
content. Other sources, scene cuts, displays and compositing after the
effect can still produce flashes. Do not use it as a substitute for
evaluating the final program output.

The normal shader and its feedback graph advance unchanged. The
presentation-only compositor samples the current result and previous
limited output, clamps each RGBA channel's difference by the requested
rate times elapsed OBS video-frame time, and writes the result into a
separate ping-pong history. The limiter operates after artist blend
and opacity. It does not modify audio, beat timing, shader time or
private simulation history. A repeated draw in the same OBS frame
presents the cached limited image without advancing its history again.

Sources and filters with SDR RGBA output are supported, including
ordinary Draw, two-buffer/named graphs and legacy feedback. Transitions
are excluded. HDR/16F output and temporary comparison wipe bypass the
limiter. The first frame after enabling, resize, shader replacement,
a gap over 250 ms, workload epoch change, or bypass seeds the history
from the current image without limiting that initial change. Disabling
restores the original output path and frees presentation history.

The two new full-output-resolution RGBA8 history surfaces have a
64 MiB per-instance and 256 MiB aggregate logical payload limit, separate
from the graph budget. These are not physical VRAM estimates and do
not include the existing compositor capture/effect surfaces. Allocation
failure or unsupported format bypasses limiting. Play shows active,
waiting, comparison bypass, HDR bypass or resource bypass based on
the latest recent native output-limit status. The native procedure
hypershader_output_limit_status returns state 0 off, 1 waiting, 2 active,
3 comparison bypass, 4 HDR bypass, 5 resource bypass. No GPU readback,
new worker or render-side lock is required. The off setting keeps
existing behavior. Actual per-channel deltas are approximate due to
8-bit quantization; extreme frame rates can stall very small steps.
The setting is not a calibrated luminance or medical safety metric.

Qualification: actual libobs/OpenGL source, attached filter, graph and
legacy feedback fixtures step black to white and back, check gradual
response, convergence, disable and raw output; filter comparison
bypass and restoration are exercised. Linux software-rendered results
do not establish physical GPU cost, HDR performance, Windows/macOS
behavior, or safety.
