#!/usr/bin/env bash
# Isolated Linux libobs tests of parser, vocabulary loading, audio and timer UI.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?built hypershader module}")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-audit-regressions.XXXXXX)"
trap 'rm -rf "$work"' EXIT
inc="$(pkg-config --variable=includedir libobs)/obs"
cd "$repo"
san=()
if [[ "${HS_AUDIT_UBSAN:-0}" == 1 ]]; then
    san=(-fsanitize=undefined -fno-sanitize-recover=undefined)
fi
for parent in default parents; do
    flags=()
    [[ "$parent" == default ]] || flags+=(-DJSMN_PARENT_LINKS)
    "${CC:-cc}" -std=c17 -Wall -Wextra -Werror "${flags[@]}" "${san[@]}" -Isrc scripts/test-jsmn.c src/jsmn.c -o "$work/json"
    "$work/json"
done
"${CC:-cc}" -std=gnu17 "${san[@]}" -Isrc -I"$inc" scripts/test-tokenizer.c src/llm/tokenizer.c src/jsmn.c $(pkg-config --libs libobs) -o "$work/tokenizer"
"${CC:-cc}" -std=gnu17 -O1 "${san[@]}" -ffunction-sections -fdata-sections -I"$inc" -Isrc -Ivendor/kissfft scripts/test-audio-audit.c src/audio/audio_processor.c src/audio/music_timing.c vendor/kissfft/kiss_fftr.c -Wl,--gc-sections $(pkg-config --libs libobs) -lpthread -lm -ldl -o "$work/audio"
"${CXX:-c++}" -std=c++17 -I"$inc" scripts/verify-reset-time-obs.cpp -o "$work/reset" $(pkg-config --libs libobs)
for probe in tokenizer audio reset; do
    mkdir "$work/$probe-home"
    args=()
    case "$probe" in
        tokenizer) args=("$work/tokenizer.json");;
        reset) args=("$module" "$data");;
    esac
    (cd "$work/$probe-home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 40 "$work/$probe" "${args[@]}") >"$work/$probe.log" 2>&1 || { tail -60 "$work/$probe.log"; exit 1; }
    grep -E 'TOKENIZER_REGRESSION_PASS|AUDIO_(PROBE|FFT)|RESET_TIME_NULL_INSTANCE_PASS' "$work/$probe.log"
done
