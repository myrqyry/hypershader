#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?built module}")"
root="$(mktemp -d /tmp/hs-pipeline-dock.XXXXXX)"
echo "Evidence: $root"
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/"{hypershader,pipeline-dock-probe}"/bin/64bit" "$cfg/plugins/hypershader/data"
cp "$module" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp -a "$repo/data/." "$cfg/plugins/hypershader/data/"
g++ -std=c++17 -fPIC -shared -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pipeline-dock-obs.cpp" -o "$cfg/plugins/pipeline-dock-probe/bin/64bit/pipeline-dock-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) $(pkg-config --libs libobs) -lobs-frontend-api
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n' >"$cfg/user.ini"
set +e
timeout 60s xvfb-run -a -s '-screen 0 1600x1000x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 obs --multi --disable-shutdown-check --no-updater >"$root/obs.log" 2>&1
rc=$?
set -e
grep '^info: PIPELINE_DOCK_CHECK' "$root/obs.log" || true
if [[ "$rc" != 0 ]] || [[ $(grep -c 'PIPELINE_DOCK_CHECK .*=1$' "$root/obs.log") != 13 ]] || grep -q 'PIPELINE_DOCK_CHECK .*=0$' "$root/obs.log"; then
 tail -60 "$root/obs.log"; exit 1
fi
