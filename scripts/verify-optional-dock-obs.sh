#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
module=$(realpath "$1")
data=$(realpath "$2")
root=$(mktemp -d /tmp/hs-optional-dock.XXXXXX)
echo "Evidence: $root"
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/hypershader/bin/64bit" "$cfg/plugins/hs-dock-probe/bin/64bit"
cp "$module" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp -a "$data" "$cfg/plugins/hypershader/data"
if [[ -n "${HS_DOCK_AFTERMARKET:-}" ]]; then
 mkdir -p "$cfg/plugins/aftermarket/bin/64bit" "$cfg/plugin_config/aftermarket"
 cp "$HS_DOCK_AFTERMARKET" "$cfg/plugins/aftermarket/bin/64bit/aftermarket.so"
 printf '{"enabled":true,"motion":true,"rules":[]}\n' >"$cfg/plugin_config/aftermarket/rules.json"
fi
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n[BasicWindow]\nDocksLocked=false\n' >"$cfg/user.ini"
g++ -std=c++17 -fPIC -shared scripts/verify-optional-dock-obs.cpp -o "$cfg/plugins/hs-dock-probe/bin/64bit/hs-dock-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) -I/usr/include/obs -lobs -lobs-frontend-api
for phase in fresh open closed; do
 timeout -k 5 35 xvfb-run -a -s '-screen 0 1280x960x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 HS_DOCK_PHASE="$phase" obs --multi --disable-shutdown-check --no-updater >"$root/$phase.log" 2>&1
 grep DOCKCHECK "$root/$phase.log"
 ! grep -q 'DOCKCHECK .*=[0]$' "$root/$phase.log" || exit 1
 expected=6; if [[ "$phase" == closed ]]; then expected=6; fi
 if [[ "$phase" == fresh ]]; then expected=11; fi
 [[ $(grep -c 'DOCKCHECK .*=[1]$' "$root/$phase.log") == "$expected" ]]
done
