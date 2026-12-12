#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:-$repo/build_x86_64/hypershader.so}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d "${TMPDIR:-/tmp}/hs-performance-panel.XXXXXX")"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$inc" $(pkg-config --cflags Qt6Core) "$repo/scripts/verify-performance-controls.cpp" -o "$work/model" $(pkg-config --libs Qt6Core libobs)
"$work/model"
"$repo/scripts/build-formula-test-core.sh" "$work"
g++ -std=c++17 -fPIC -O2 -I"$repo/src" -I"$inc" $(pkg-config --cflags Qt6Widgets Qt6Test) "$repo/scripts/verify-performance-panel.cpp" "$work/libformula-test.a" -pthread -o "$work/panel" $(pkg-config --libs Qt6Widgets Qt6Test libobs)
g++ -std=c++17 -fPIC -shared -I"$inc" "$repo/scripts/program-color-fixture.cpp" -o "$work/aftermarket.so" $(pkg-config --libs libobs)
mkdir "$work/home"
cp -a "$data" "$work/data"
mkdir -p "$work/data/shaders/tests"
cat > "$work/data/shaders/tests/performance_modulation_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.25
// Keep TEXCOORD0 live even on drivers optimizing unused vertex inputs.
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,saturate(fragCoord.x/128.),0,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
# Default isolated Mesa run; explicit hardware mode uses the caller's display.
runner=(xvfb-run -a)
if [[ "${HS_TEST_SOFTWARE_GL:-1}" == 0 ]]; then
  : "${DISPLAY:?Hardware test requires an active GPU-backed display}"
  runner=()
fi
if ! (cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE="${HS_TEST_SOFTWARE_GL:-1}" "${runner[@]}" timeout 35 "$work/panel" "$module" "$work/data" "$work/aftermarket.so") >"$work/result.log" 2>&1; then
 if [[ -n "${HS_TEST_LOG:-}" ]]; then cp "$work/result.log" "$HS_TEST_LOG"; fi
 grep -E '^PERFORMANCE_PANEL_INTERACTION|^PERFORMANCE_PANEL controls' "$work/result.log" || true
 tail -65 "$work/result.log";exit 1
fi
if [[ -n "${HS_TEST_LOG:-}" ]]; then cp "$work/result.log" "$HS_TEST_LOG"; fi
grep -E 'Loading up OpenGL|OpenGL loaded successfully|Adapter:|OpenGL renderer|^(PERFORMANCE_(PANEL|MODULATION|PCM|FORMULA)|LIGHT_PAD)' "$work/result.log"
