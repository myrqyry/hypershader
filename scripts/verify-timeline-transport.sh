#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
shader="$(realpath "$1")"
timeline="$(realpath "$2")"
timelineData="$(realpath "$3")"
root=$(mktemp -d /tmp/hs-timeline-transport.XXXXXX)
echo "Evidence: $root"
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/"{timeline,hypershader,transport-probe}"/bin/64bit" "$cfg/plugins/"{timeline,hypershader}"/data"
cp "$shader" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp "$timeline" "$cfg/plugins/timeline/bin/64bit/timeline.so"
cp -a "$repo/data/." "$cfg/plugins/hypershader/data/"
cp -a "$timelineData/." "$cfg/plugins/timeline/data/"
mkdir -p "$cfg/plugins/hypershader/data/shaders/tests"
cat > "$cfg/plugins/hypershader/data/shaders/tests/transport_probe.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform float audio_beat_phase;
uniform float audio_bar_phase;
uniform float audio_bpm;
uniform float audio_beat;
struct VertData {float4 pos : POSITION;float2 uv : TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1.0),ViewProj);return v;}
float4 PS(VertData v) : TARGET {return float4(audio_beat_phase,audio_bar_phase,max(audio_bpm/300.0,audio_beat),1.0);}
technique Draw {pass {vertex_shader=VSDefault(v);pixel_shader=PS(v);}}
SHADER
cat > "$cfg/plugins/hypershader/data/shaders/tests/semantic_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.25
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,0,audio_bpm/300.0,1.0);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
cat > "$cfg/plugins/hypershader/data/shaders/tests/semantic_transition.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.25
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,hs_transition_progress,0,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
"$repo/scripts/build-formula-test-core.sh" "$root"
g++ -std=c++17 -fPIC -shared -I"$repo/src" -I/usr/include/obs "$repo/scripts/verify-timeline-transport-obs.cpp" "$root/libformula-test.a" -pthread -o "$cfg/plugins/transport-probe/bin/64bit/transport-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) -lobs -lobs-frontend-api
ffmpeg -hide_banner -loglevel error -f lavfi -i 'sine=frequency=440:duration=8' -ar 48000 "$root/clock.wav"
cp "$root/clock.wav" "$root/replacement.wav"
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n' >"$cfg/user.ini"
set +e
timeout 60s nice -n 10 xvfb-run -a -s '-screen 0 1600x1000x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" SYNAPSE_TEST_WAV="$root/clock.wav" SYNAPSE_TEST_WAV_ALT="$root/replacement.wav" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 obs --multi --disable-shutdown-check --no-updater >"$root/obs.log" 2>&1
rc=$?
set -e
echo "OBS_EXIT=$rc"
grep -E 'TRANSPORT(CHECK|PIXELS)' "$root/obs.log" || true
[[ "$rc" == 0 ]]
[[ $(grep -c 'TRANSPORTCHECK .*=1$' "$root/obs.log") == 65 ]]
! grep -q 'TRANSPORTCHECK .*=0$' "$root/obs.log"
