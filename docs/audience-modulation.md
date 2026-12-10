# Audience modulation (Synapse)

Arm Timeline's **Tools → Timeline Crowd Conductor** against a shared
Chatterino12 channel and an existing linked Macro Strip control. Any native
hypershader effect can declare:

```hlsl
uniform float hs_audience_level;
uniform float hs_audience_present;
```

Level is the smoothed 0–1 participation envelope; present is 1 for a
current armed session (including idle zero), 0 for unavailable. Both are
host-owned float uniforms, not saved user sliders. The producer owns
session, channel scope and authorization. No additional activation setting,
chat connection, or credentials are needed in hypershader.

Add **Crowd Glow** (`shaders/root/filter.crowd_glow.effect`) to a video
source using the hypershader filter. Glow Strength, Glow Tint and Edge
Focus are shader-owned controls. Idle, stale or disarmed input preserves
the original image. Existing shader audio and musical clock inputs remain
independent.

One source-lifetime-managed worker polls the optional Timeline module
every 100 ms, shared across all instances. Render callbacks only try-lock
a cached caller-owned observation; they never resolve a module or call
the provider. The original 750 ms monotonic freshness is preserved.
Failed reads and contention give zero/unavailable. Graph passes rebind
the same render snapshot; audience-dependent shaders cannot enter the
exact static composition optimization. Shader uniforms are applied only
when their declared type is float.

The SDK snapshot is byte-identical to Renderloom's canonical
`include/synapse/audience_envelope_v1.hpp`. No mandatory dependency on
Renderloom or Timeline is introduced.

## Verification

```sh
scripts/verify-audience.sh /path/to/hypershader.so /path/to/timeline.so /path/to/timeline/data
```

Native OBS32 isolated profile, actual Timeline dialog, synthetic normalized
Chatterino bridge messages, actual hypershader source and attached Crowd
Glow filter, GPU readback under software OpenGL. The fixture verifies
idle, active, stale, recovered, decay and disarmed pixel values; 14 checks.
The existing musical transport/intent integration independently passed
37 checks against the latest Timeline build. Live authenticated audience,
hardware timing, all transition and graph permutations, Windows/macOS and
browser consumers remain unqualified.
