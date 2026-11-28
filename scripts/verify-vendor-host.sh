#!/usr/bin/env bash
# Linux real-host probe, isolated configuration; never installs into a user OBS.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"; data="$(realpath "$2")"
work="$(mktemp -d /tmp/hs-vendor-host.XXXXXX)"
echo "Evidence: $work"
mkdir -p "$work"/{home,config,data,cache,runtime,modules,assets/hypershader,assets/hs-vendor-host}
chmod 700 "$work/runtime"
cp "$module" "$work/modules/hypershader.so"
cp -a "$data/." "$work/assets/hypershader/"
mkdir -p "$work/assets/hypershader/shaders/tests"
cat > "$work/assets/hypershader/shaders/tests/vendor_probe.effect" <<'SHADER'
#include "../../stdlib/hypershader_standard.glsl"
uniform float amount; // @min 0 @max 1 @step 0.01 @default 0.25
uniform float extra; // @min 0 @max 1 @step 0.01 @default 0.2
void hs_shade_pixel(out vec4 fragColor,in vec2 fragCoord){fragColor=float4(amount,extra,0,1);}
HYPERSHADER_PIXEL_WRAPPER
SHADER
inc="$(pkg-config --variable=includedir libobs)/obs"
g++ -std=c++17 -fPIC -shared -O2 -I"$inc" $(pkg-config --cflags Qt6Widgets) "$repo/scripts/verify-vendor-host.cpp" -o "$work/modules/hs-vendor-host.so" $(pkg-config --libs Qt6Widgets libobs) -lobs-frontend-api
config="$work/config/obs-studio"
mkdir -p "$config/plugin_config/obs-websocket"
printf '%s\n' '{"first_load":false,"server_enabled":false,"alerts_enabled":false,"auth_required":true}' > "$config/plugin_config/obs-websocket/config.json"
printf '[General]\nFirstRun=true\n[OBSWebSocket]\nServerEnabled=false\n' > "$config/user.ini"
printf '[General]\nFirstRun=true\n[OBSWebSocket]\nServerEnabled=false\n' > "$config/global.ini"
status=0
env HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_CACHE_HOME="$work/cache" XDG_RUNTIME_DIR="$work/runtime" OBS_PLUGINS_PATH="$work/modules" OBS_PLUGINS_DATA_PATH="$work/assets" HS_VENDOR_HOST_RESULT="$work/result" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 35 /usr/bin/obs --multi --disable-missing-files-check --verbose >"$work/host.log" 2>&1 || status=$?
grep -E 'VENDOR_HOST_|WebSocket vendor API|obs-websocket.*Module loaded|WebSocket server is enabled' "$work/host.log" || true
echo "HOST_PROCESS_EXIT=$status"
if [[ "$status" == 0 && -f "$work/result" ]] && grep -qx PASS "$work/result" && ! grep -q 'WebSocket server is enabled, starting' "$work/host.log"; then exit 0; fi
tail -50 "$work/host.log"
exit 1
