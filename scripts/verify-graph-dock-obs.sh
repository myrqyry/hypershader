#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?built hypershader.so}")"
root="$(mktemp -d /tmp/hs-graph-dock-probe.XXXXXX)"
echo "Evidence: $root"
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/"{hypershader,graph-dock-probe}"/bin/64bit" "$cfg/plugins/hypershader/data"
cp "$module" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp -a "$repo/data/." "$cfg/plugins/hypershader/data/"
g++ -std=c++17 -fPIC -shared -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-graph-dock-obs.cpp" -o "$cfg/plugins/graph-dock-probe/bin/64bit/graph-dock-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) $(pkg-config --libs libobs) -lobs-frontend-api
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n' >"$cfg/user.ini"
set +e
timeout 100s nice -n 10 xvfb-run -a -s '-screen 0 1600x1000x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 obs --multi --disable-shutdown-check --no-updater >"$root/obs.log" 2>&1
rc=$?
set -e
echo "OBS_EXIT=$rc"
grep -E 'GRAPH_DOCK_(CHECK|PIXEL|ANIMATION_RANGE)' "$root/obs.log" || true
if [[ "$rc" != 0 ]] || [[ $(grep -c 'GRAPH_DOCK_CHECK .*=1$' "$root/obs.log") != 34 ]] || grep -q 'GRAPH_DOCK_CHECK .*=0$' "$root/obs.log"; then
 tail -65 "$root/obs.log"
 exit 1
fi
