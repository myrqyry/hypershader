#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
hs="$(realpath "$1")"; sight="$(realpath "$2")"; sightData="$(realpath "$3")"
work="$(mktemp -d /tmp/hs-neural-tensor.XXXXXX)"
echo "Evidence: $work"
g++ -std=c++17 -O2 -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/test-neural-tensor.cpp" -o "$work/unit" -lobs
"$work/unit"
qtflags=();qtlibs=()
if [[ "${HYPER_NEURAL_QT:-0}" == 1 ]];then
 read -r -a qtflags <<< "$(pkg-config --cflags Qt6Widgets)"
 read -r -a qtlibs <<< "$(pkg-config --libs Qt6Widgets)"
 qtflags+=(-fPIC -DHS_NEURAL_QT)
fi
g++ -std=c++17 -O2 "${qtflags[@]}" -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-neural-tensor-obs.cpp" -o "$work/probe" -lobs -pthread "${qtlibs[@]}"
cp -a "$repo/data" "$work/data"
mkdir -p "$work/data/shaders/tests" "$work/home"
cat > "$work/data/shaders/tests/neural_tensor_probe.effect" <<'FX'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.15
uniform float density; // @min 0 @max 1 @step 0.01 @default 0.1
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,density,frac(fragCoord.x*.013),1);}
HYPERSHADER_PIXEL_WRAPPER
FX
runner=(xvfb-run -a)
if [[ "${HYPER_NEURAL_DIRECT:-0}" == 1 ]];then runner=();fi
(cd "$work/home"; HOME="$PWD" XDG_CONFIG_HOME="$PWD" "${runner[@]}" timeout 120 "$work/probe" "$sight" "$sightData" "$hs" "$work/data") >"$work/result.log" 2>&1 || { tail -45 "$work/result.log";exit 1; }
if grep -Eq "device_draw .GL. failed|Error compiling shader|No vertex shader specified" "$work/result.log";then tail -35 "$work/result.log";exit 1;fi
grep -E '^(SD_)?NEURAL_(SHADER |UI |ACTIVE |ZERO )' "$work/result.log"
