#!/usr/bin/env bash
# Isolated actual producer + actual hypershader consumer, no installation.
set -euo pipefail
[[ $# == 5 ]] || { echo "Usage: $0 TFLM_ROOT SIGHT_MODULE SIGHT_DATA HYPERSHADER_MODULE WORK_DIR" >&2; exit 2; }
tflm="$(realpath "$1")"; sight="$(realpath "$2")"; sight_data="$(realpath "$3")"; shader="$(realpath "$4")"; work="$(realpath -m "$5")"
cd "$(dirname "$0")/.."
mkdir -p "$work"
rel=gen/linux_x86_64_default_gcc
gen="$tflm/$rel"
"${CXX:-c++}" -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" -I"$gen/genfiles" \
 scripts/verify-sight-presence-obs.cpp "$gen/obj/core/$rel/genfiles/tensorflow/lite/micro/examples/person_detection/testdata/"{person,no_person}_image_data.o \
 $(pkg-config --libs libobs) -pthread -o "$work/check"
for mode in probe wash; do
 args=(); if [[ "$mode" == wash ]]; then args=(wash); fi
 xvfb-run -a timeout 30 "$work/check" "$sight" "$sight_data" "$shader" "$PWD/data" "${args[@]}" > "$work/$mode.log" 2>&1 || { cat "$work/$mode.log"; exit 1; }
 grep -F 'SIGHT_MICRO_PRESENCE_20261206' "$work/$mode.log"
 grep -F 'HYPERSHADER_MICRO_PRESENCE' "$work/$mode.log" | grep -F 'pass=1'
 if grep -Eq 'Double destroy|UI task could not be queued' "$work/$mode.log"; then exit 3; fi
done
