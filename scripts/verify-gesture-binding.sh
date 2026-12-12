#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"; data="$(realpath "$2")"
provider="$(realpath "$3")"; providerData="$(realpath "$4")"
work="$(mktemp -d /tmp/hs-gesture-binding.XXXXXX)"
echo "Evidence: $work"
inc="$(pkg-config --variable=includedir libobs)/obs"
"$repo/scripts/build-formula-test-core.sh" "$work"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$inc" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/verify-gesture-binding-obs.cpp" "$work/libformula-test.a" -pthread -o "$work/probe" $(pkg-config --libs Qt6Widgets libobs x11 xtst)
mkdir "$work/home"
cp -a "$data" "$work/data"
mkdir -p "$work/data/shaders/tests"
cat > "$work/data/shaders/tests/gesture_binding_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 2 @step 0.01 @default 0.5
uniform float other; // @min 0 @max 2 @step 0.01 @default 0.4
uniform float third; // @min 0 @max 2 @step 0.01 @default 0.6
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount/2.,other/2.,third/2.,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
if ! (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 45 "$work/probe" "$module" "$work/data" "$provider" "$providerData") >"$work/result.log" 2>&1; then
 tail -80 "$work/result.log";exit 1
fi
grep -E '^(GESTURE_|MATRIX_)' "$work/result.log"
