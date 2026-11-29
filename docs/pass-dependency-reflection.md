# Pass-local dependency qualification

The whole-effect uniform whitelist cannot distinguish a pure preprocessing
pass from a later temporal pass in the same effect. The native graph already
has explicit transient/persistent descriptors and interval-based allocation
owners. Transient alone is NOT a purity certificate: a transient pass can
read time, audio, history, external textures or another dynamic pass.
Moreover, a later logical transient may overwrite an earlier pass's physical
texture when the earlier interval expires.

## Verified reflection seam (OBS 32.2 OpenGL)

No private libobs struct layout is necessary. On a newly compiled candidate
inside its graphics context, with no active effect or loaded shaders:

1. Resolve the named technique using gs_effect_get_technique.
2. gs_technique_begin returns its actual pass count.
3. For every pass, begin it, inspect both gs_get_vertex_shader and
   gs_get_pixel_shader with gs_shader_get_num_params/by_idx/param_info,
   then end the pass. Union the dependency sets.
4. End the technique. Reject incomplete/unknown reflection or a busy
   graphics context. Ending clears mutable effect bindings; perform before
   installing the candidate and before binding user controls.

OBS source libobs/graphics/effect.c and effect-parser.c confirm that each
stage has its own compiled shader and parameter list, including helper
dependencies. Public graphics.h exposes the necessary functions.
scripts/verify-pass-dependencies.cpp verifies actual compiled stage reflection:
pure pass = ViewProj/image/amount (including helper's references);
state pass = ViewProj/vertex_offset/hs_pass_static/hs_pass_state_previous/hs_time;
Draw = ViewProj/hs_pass_static. Three exact matches on NVIDIA RTX 2070 SUPER
and Mesa llvmpipe. No draw or private ABI access needed. This is a probe,
not a production caching implementation; D3D/Metal not qualified.

Run:
  g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" scripts/verify-pass-dependencies.cpp -o /tmp/hs-pass-dependencies $(pkg-config --libs libobs)
  /tmp/hs-pass-dependencies
  xvfb-run -a /tmp/hs-pass-dependencies

## Conservative implementation boundary

First production candidate: direct certified SDR source, graph transient
pass with exclusive owner (no later alias), image + ViewProj + pass geometry
+ known static scalar controls only. Key on producer generation/revision,
exact relevant control words, shader generation, graph size/scale/format,
graphics context/state and workload epoch. Do not infer equality from
a repeated texture pointer. Capture upstream normally in mixed graphs at
first; only skip the certified pass's draw, never advance or skip temporal
history differently. A subsequent extension can propagate exact tokens
through the dependency DAG, admitting downstream passes only when every
input token is certified. Dynamic, unknown, feedback, aliased, expired,
external channels and side effects fail closed. No extra texture allocation
or change to interval planner in the first implementation.

On invalidation (including reset, shader swap, resource release, source
identity/generation change, unknown token or failed draw) clear certificates.
Do not store a pass token until its output succeeded and producer still
certifies the same input. Keep final Draw and history swaps intact. Count
actual technique executions and hits; mixed-graph regression must prove
animated output keeps changing, static result pixels match baseline,
source/control changes refresh, unknown revision resumes, and alias owners
cannot accidentally reuse overwritten data. Only add new GPU resources
after measuring net benefit against current reservations.

## Actual producer/consumer benchmark

Separate Sight native acceptance loads the actual generator and this branch's
483a8fe module. Real CUDA three-frame generation and Optical Halation
comparison: 20/0 source and shader draws, 20 hits, identical output,
preview and scalar update fallback/recovery. Two NVIDIA tests gave median
0.023792–0.023936 to 0.008720–0.008800ms at native 128, and
0.190128–0.190400 to 0.028688–0.028928ms at resized 1024. These are isolated
GPU source/filter render times, not full OBS frame or inference gains.
See Sight docs/native-sd-generator.md for reproducible commands.
