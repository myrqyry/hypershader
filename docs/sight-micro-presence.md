# Sight Micro Presence interop — 2026-12-06

Sight b3fcd05 provides the opt-in local CPU person classifier.
hypershader consumes its source-local read-only procedure without
starting a model or owning a texture. Two shader floats distinguish
availability and normalized raw score. Existing Use Sight opt-in,
same-source unique upstream analysis path, maximum 500 ms age,
strict signed score range and positive sequence validation apply.
Missing data returns zero. No new modulation-matrix route ID.
The shipped Presence Wash has controllable color, mix and activation
score and uses a smooth transition across 0.2 score units.

RED: previous installed hypershader with actual Sight producer failed
high, low, and recovery pixel assertions. GREEN: isolated new module
compiled with frontend/Qt and ONNX/LiteRT backends off. On actual
libobs 32.0.1 with Mesa llvmpipe under Xvfb, the raw shader probe mapped
real scores 113 and -57 to red values 240 and 71 (one-byte tolerance),
blue 255 and green 0. Production Presence Wash with test mix 1, magenta
color and threshold .5 produced the expected magenta pixel at the
positive score and pixel-exact negative baseline. Both runs passed
disabled, recovered, consumer opt-out, opt-in restoration and detached
tests. Opt-out and detachment compared all 147456 RGBA bytes against
baseline. Initial harness lacked UI task dispatch and logged a teardown
error; fixed with existing queued dispatcher pattern, subsequent tests
show neither error. The isolated build logs no native MediaPipe backend
on opt-out; this was intentional and no fallback model was used.

Reproduce with the pinned native TFLM fixture objects and qualified
Sight candidate:
```sh
scripts/verify-sight-presence-obs.sh "$TFLM_ROOT" "$SIGHT_MODULE" \
 "$SIGHT_DATA" "$HYPERSHADER_MODULE" "$WORK_DIR"
```

New shader release asset pinned; test probe excluded. Graph uniform
binding implemented but not independently exercised through multiple
passes. No full shader suite, real camera, performance/accelerated GPU
test, UI build/installation or push. Existing OBS installation unchanged.

## Main branch qualification

Transferred only the presence integration from fc9e82b onto main
after fast-forwarding the local branch from ffbc440 to aee1364
(the recorded origin/main). Rebuilt on the main baseline and both
real paired-module fixture tests passed all seven checks. Resolved
the release inventory conflict by retaining main's inventory and
pinning the four changed/new assets. The feature branch and its
other worktrees remain intact.

## Full mainline reconciliation

Merged the retained Voronoi/Pipeline Studio branch into main. Preserved
main's presence qualification notes and reconciled all 211 tracked data
asset decisions against the merged index. Full Qt/frontend/native graph
build passed. Ten pipeline unit scripts, 26 dock wiring checks, both
real installed-Sight presence render cases, Voronoi assembly render
suite, three native optional-dock lifecycle phases and all 20 Pipeline
Studio GUI checks passed. This is local software OpenGL acceptance,
not a new accelerated-GPU or cross-platform qualification.

Installed reconciled Qt/native-graph module from 545f700 into both
supported OBS plugin layouts while OBS was closed. Six staged file
changes were hash-verified with backups of replaced files. Both real
presence render tests passed again against the installed module and
installed Sight; modern and legacy module bytes match. Removed the
redundant staging directory and retired the merged local feature branch.
Rollback receipt is retained on the Windows storage volume. No scenes
or user dock settings changed.
