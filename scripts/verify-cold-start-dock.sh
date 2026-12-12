#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
root="$(mktemp -d /tmp/hs-cold-dock.XXXXXX)"
trap 'rm -rf "$root"' EXIT
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/"{hypershader,cold-dock-probe}"/bin/64bit" "$cfg/plugins/hypershader/data"
cp "$module" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp -a "$repo/data/." "$cfg/plugins/hypershader/data/"
g++ -std=c++17 -fPIC -shared -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-cold-start-dock.cpp" -o "$cfg/plugins/cold-dock-probe/bin/64bit/cold-dock-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) $(pkg-config --libs libobs) -lobs-frontend-api
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n[BasicWindow]\nDocksLocked=false\n' > "$cfg/user.ini"
set +e
timeout -k 5 55 xvfb-run -a -s '-screen 0 1280x960x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 obs --multi --disable-shutdown-check --no-updater > "$root/obs.log" 2>&1
rc=$?
set -e
grep -E "COLD_DOCK|COLD_REPAIR|COLD_EXPORT" "$root/obs.log" || true
if [[ "$rc" != 0 ]] || [[ $(grep -c 'COLD_DOCK .*=[1]$' "$root/obs.log") != 16 ]] || grep -q 'COLD_DOCK .*=[0]$' "$root/obs.log"; then tail -45 "$root/obs.log";exit 1;fi
