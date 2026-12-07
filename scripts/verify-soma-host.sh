#!/usr/bin/env bash
# Optional Linux desktop qualification, with no access to the user's home,
# display, network, live profile or installed third-party plugins.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
soma="$(realpath "${1:?Soma module .so}")"
soma_data="$(realpath "${2:?Soma data directory}")"
hyper="$(realpath "${3:?hypershader module .so}")"
sdk="${4:-/usr/local}"
host=/usr/bin/obs
bundled=/usr/lib/x86_64-linux-gnu/obs-plugins
legacy=/usr/local/lib/obs-plugins
work="$(mktemp -d /tmp/hyper-soma-host.XXXXXX)"
echo "Evidence: $work"
mkdir -p "$work/modules" "$work/resources/soma-host-probe" "$work/bundled" "$work/empty" \
         "$work/home/config/obs-studio" "$work/home/runtime"
chmod 700 "$work/home/runtime"
g++ -std=c++17 -fPIC -shared -I"$sdk/include/obs" "$root/scripts/verify-soma-host.cpp" \
    $(pkg-config --cflags --libs Qt6Widgets Qt6Network) -L"$sdk/lib" \
    -Wl,-rpath,"$sdk/lib" -lobs -lobs-frontend-api -o "$work/modules/soma-host-probe.so"
cp "$soma" "$work/modules/live-latent-lab-soma.so"
cp "$hyper" "$work/modules/hypershader.so"
cp -a "$soma_data" "$work/resources/live-latent-lab-soma"
cp -a "$root/data" "$work/resources/hypershader"
cp -a "$root/tools/shader-builder" "$work/resources/hypershader/builder"
for m in obs-ffmpeg obs-x264 obs-outputs rtmp-services obs-transitions image-source obs-filters; do
    cp "$bundled/$m.so" "$work/bundled/"
done
printf '[General]\nFirstRun=true\n' > "$work/home/config/obs-studio/user.ini"
env -i PATH=/usr/bin:/bin LANG=C.UTF-8 HOME="$work/home" \
    XDG_CONFIG_HOME="$work/home/config" XDG_DATA_HOME="$work/home/data" \
    XDG_CACHE_HOME="$work/home/cache" XDG_RUNTIME_DIR="$work/home/runtime" \
    OBS_PLUGINS_PATH="$work/modules" OBS_PLUGINS_DATA_PATH="$work/resources" \
    QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true LP_NUM_THREADS=4 \
    DBUS_SESSION_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" \
    DBUS_SYSTEM_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" \
    PULSE_SERVER="unix:$work/home/runtime/nonexistent-pulse" SOMA_HOST_RECEIPT="$work/receipt" SOMA_PARTICLE_PROBE="${SOMA_PARTICLE_PROBE:-0}" \
    xvfb-run -a -s '-screen 0 1280x720x24' timeout --kill-after=5 60 \
    bwrap --unshare-net --die-with-parent --ro-bind / / --bind "$work" "$work" \
    --tmpfs /home --tmpfs /run/user --dev /dev --proc /proc \
    --ro-bind "$work/bundled" "$bundled" --ro-bind "$work/empty" "$legacy" \
    --chdir "$work" "$host" --multi --disable-missing-files-check >"$work/host.log" 2>&1 || {
        tail -70 "$work/host.log"; exit 1;
    }
cat "$work/receipt"
grep -q '^PASS ' "$work/receipt"
grep -F '[live-latent-lab-soma] plugin unloaded' "$work/host.log"
