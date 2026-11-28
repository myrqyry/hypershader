# Before/after comparison

Select a ready, enabled HyperShader filter in the Play dock. Use the
Compare selector to choose Left / right or Top / bottom, then move the
position slider. The original upstream image occupies the left or top
region; the other region shows the processed output, including the
artist's current opacity and blend settings. Zero shows all processed
output; 100% shows all original input. Compare off restores normal
presentation.

**This is a live filter-output comparison, not a separate preview.**
It is visible in program, recording and stream output whenever the
filter is used there. Use it deliberately; do not enable it on a live
program scene unless that is intended. Generators and transitions do
not expose comparison because they have no unambiguous original frame.

The dock renews a 1.5-second temporary request, and cancels it when
hidden, bypassed, closed or switched to another instance/revision.
Native shader replacement clears the request. With no renewal it
expires on the next render. Neither the comparison position nor its
activation is persisted in OBS settings. An in-process native procedure
hypershader_compare_wipe accepts mode 0 (off), 1 (left/right), or 2
(top/bottom), integer position 0–1000, and returns ok. The caller must
renew any enabled request. This is not an exposed WebSocket operation.

## Rendering

The filter snapshots the packed atomic request before rendering.
The existing output compositor compares the captured upstream frame
with the already-produced effect. It does not draw the artist shader
twice, mutate graph/feedback history, read pixels back from the GPU,
or perform a source settings update on a slider move. If no artist
composition is enabled the after side uses the raw effect; otherwise
the existing composite is preserved. The existing lazy compositor
initialization and offscreen target allocation may incur a first-use
cost. A non-composited single-pass filter gains an offscreen render
and final composite while comparison is active. Render-scale and
graph resource budgets remain in force.

## Qualification

Native Mesa OpenGL fixtures verify both orientations and endpoints,
invalid commands, expiry, unsaved state and existing composition at
50% scale for single-pass, legacy feedback and two-buffer graphs.
A graph simulation advances while the visible output is entirely
original, and reveals the advanced state when comparison ends.
The real Qt dock test verifies original and processed pixels, immediate
hide cancellation and old-target cancellation after changing the
selection. The normal rendering paths retain their zero settings-read
regression. Physical GPU performance, translucent/HDR equivalence
and non-Linux backends have not been independently qualified.
