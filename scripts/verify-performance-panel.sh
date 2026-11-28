#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:-$repo/build_x86_64/hypershader.so}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-performance-panel.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$inc" $(pkg-config --cflags Qt6Core) "$repo/scripts/verify-performance-controls.cpp" -o "$work/model" $(pkg-config --libs Qt6Core libobs)
"$work/model"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$inc" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/verify-performance-panel.cpp" -o "$work/panel" $(pkg-config --libs Qt6Widgets libobs)
mkdir "$work/home"
cp -a "$data" "$work/data"
mkdir -p "$work/data/shaders/tests"
cat > "$work/data/shaders/tests/performance_modulation_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.25
uniform float extra; // @min 0 @max 1 @step 0.01 @default 0.2
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,extra,0,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
if ! (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 55 "$work/panel" "$module" "$work/data") >"$work/result.log" 2>&1; then
 grep -E "^PERFORMANCE_|morph_start|morph_status" "$work/result.log" || true; tail -65 "$work/result.log";exit 1
fi
grep -E '^PERFORMANCE_(PANEL|MODULATION|PCM|IN_PLACE|CACHE|NAMED_LOOK|TIMED_MORPH|BEAT_MORPH|MORPH_(MID|END|UNDO|STOP|EXTERNAL|WAIT)|MULTI_PCM|CONTROLLER_UI|CONTROL_BUS_UI|RENDER_TELEMETRY|COMPARE_UI|HOTKEY_UI|EXTERNAL_HOTKEY|TEMPO_UI|SCOPE_UI|STEREO_UI|SMOOTHING_UI|LIMITER_UI|REACTION_PREVIEW|EXPRESSION_UI|OVERLAY(_LIFECYCLE|_TARGET|_MORPH)?)' "$work/result.log"
