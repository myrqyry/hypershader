#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?built hypershader.so}")"
root="$(mktemp -d /tmp/hs-library-hover.XXXXXX)"
echo "Evidence: $root"
# Keep the log, not another copy of the plugin and scratch OBS profile.
trap 'rm -rf -- "$root/home"' EXIT
cfg="$root/home/.config/obs-studio"
mkdir -p "$cfg/plugins/"{hypershader,library-hover-probe}"/bin/64bit" "$cfg/plugins/hypershader/data"
cp "$module" "$cfg/plugins/hypershader/bin/64bit/hypershader.so"
cp -a "$repo/data/." "$cfg/plugins/hypershader/data/"
g++ -std=c++17 -fPIC -shared -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-library-hover-obs.cpp" -o "$cfg/plugins/library-hover-probe/bin/64bit/library-hover-probe.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test) $(pkg-config --libs libobs) -lobs-frontend-api
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n' >"$cfg/user.ini"
timeout 45s xvfb-run -a -s '-screen 0 1600x1000x24' env HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config" XDG_CACHE_HOME="$root/home/.cache" XDG_DATA_HOME="$root/home/.local/share" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 obs --multi --disable-shutdown-check --no-updater >"$root/obs.log" 2>&1 || { tail -40 "$root/obs.log";exit 1; }
if [[ -n "${HS_LIBRARY_INPUT_CATEGORY_ONLY:-}" ]]; then
    grep 'LIBRARY_INPUT_CATEGORY' "$root/obs.log"
    grep -q 'LIBRARY_INPUT_CATEGORY .* PASS=1' "$root/obs.log"
else
    grep 'LIBRARY_HOVER' "$root/obs.log"
    grep -q 'LIBRARY_HOVER .* PASS=1' "$root/obs.log"
fi
