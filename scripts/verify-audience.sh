#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
shader="$(realpath "$1")"
timeline="$(realpath "$2")"
timelineData="$(realpath "$3")"
shaderData="$(realpath "${4:-$repo/data}")"
root=$(mktemp -d /tmp/hs-audience.XXXXXX)
echo "Evidence: $root"
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/"{timeline,hypershader,audience-probe}"/bin/64bit" "$cfg/plugins/"{timeline,hypershader}"/data"
cp "$shader" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp "$timeline" "$cfg/plugins/timeline/bin/64bit/timeline.so"
cp -a "$shaderData/." "$cfg/plugins/hypershader/data/"
cp -a "$timelineData/." "$cfg/plugins/timeline/data/"
mkdir -p "$cfg/plugins/hypershader/data/shaders/tests"
cat > "$cfg/plugins/hypershader/data/shaders/tests/audience_probe.effect" <<'SHADER'
uniform float4x4 ViewProj;
uniform float hs_audience_level;
uniform float hs_audience_present;
struct VertData {float4 pos : POSITION;float2 uv : TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1.0),ViewProj);return v;}
float4 PS(VertData v) : TARGET {return float4(hs_audience_level,hs_audience_present,0.25,1.0);}
technique Draw {pass {vertex_shader=VSDefault(v);pixel_shader=PS(v);}}
SHADER
g++ -std=c++17 -fPIC -shared -I"$repo/src" -I/usr/include/obs "$repo/scripts/verify-audience-obs.cpp" -o "$cfg/plugins/audience-probe/bin/64bit/audience-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) -lobs -lobs-frontend-api
mkdir -p "$cfg/plugin_config/timeline"
python3 - "$cfg/plugin_config/timeline/macro_buttons.json" <<'PYJSON'
import json,sys
a="aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa"
b="bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb"
def binding(uuid,key):return dict(sourceUuid=uuid,key=key,type="int")
record=dict(id="instrument",label="Instrument",type=-1,control="linked-knob",binding=binding(a,"width"),links=[dict(binding=binding(b,"width"),**{"from":0,"to":100,"curve":"linear"})])
with open(sys.argv[1],"w") as f:json.dump(dict(version=1,buttons=[record]),f)
PYJSON
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n' >"$cfg/user.ini"
set +e
timeout 45s nice -n 10 xvfb-run -a -s '-screen 0 1600x1000x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 obs --multi --disable-shutdown-check --no-updater >"$root/obs.log" 2>&1
rc=$?
set -e
echo "OBS_EXIT=$rc"
grep -E 'AUDIENCE(CHECK|PIXELS)' "$root/obs.log" || true
[[ "$rc" == 0 ]]
[[ $(grep -c 'AUDIENCECHECK .*=1$' "$root/obs.log") == 14 ]]
grep -q 'AUDIENCECHECK failures=0$' "$root/obs.log"
! grep 'AUDIENCECHECK .*=0$' "$root/obs.log" | grep -v 'AUDIENCECHECK failures=0$'
