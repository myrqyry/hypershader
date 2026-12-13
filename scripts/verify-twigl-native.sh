#!/usr/bin/env bash
# Isolated real native loader plus source pixel tests for original fixtures.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:-$root/build_x86_64/hypershader.so}")"
data="$(realpath "${2:-$root/data}")"
work="$(mktemp -d "${HS_TWIGL_TMPDIR:-/tmp}/hs-twigl.XXXXXX")"
trap 'rm -rf "$work"' EXIT
mkdir "$work/fixtures" "$work/home" "$work/pixel"
HS_TWIGL_FIXTURES="$work/fixtures" node "$root/scripts/verify-twigl.js"
node - "$root" "$work/pixel" <<'NODE'
const fs=require('node:fs'),path=require('node:path'),api=require(process.argv[2]+'/tools/shader-builder/twigl.js');
for(const [file,code] of [['gradient','o=vec4(FC.xy/r,0.25,1.0);'],['feedback','o=vec4(texture(b,FC.xy/r).rgb+vec3(0.05),1.0);']]){
 const draft=api.prepare(code,'geekest');if(!draft.native)throw Error(draft.nativeError);
 fs.writeFileSync(path.join(process.argv[3],file+'.effect'),draft.native);
}
NODE
inc="$(pkg-config --variable=includedir libobs)/obs"
for name in probe-webgl2-native verify-twigl-native; do
  c++ -std=c++17 -O2 -I"$inc" "$root/scripts/$name.cpp" -o "$work/$name" $(pkg-config --libs libobs)
done
runner=(xvfb-run -a)
if [[ "${HS_TWIGL_CURRENT_DISPLAY:-0}" == 1 ]]; then : "${DISPLAY:?Current X11 display required}"; runner=(); fi
export LD_LIBRARY_PATH="$(dirname "$module"):${LD_LIBRARY_PATH:-}"
(
 cd "$work"; HOME="$work/home" XDG_CONFIG_HOME="$work/home" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 60 "$work/probe-webgl2-native" "$module" "$data" "$work/fixtures" "$work/results.tsv"
) >"$work/compile.log" 2>&1 || { tail -40 "$work/compile.log"; exit 1; }
cat "$work/results.tsv"
awk -F '\t' 'NR>1 && $2!="succeeded"{bad=1} END{exit bad||NR<2}' "$work/results.tsv"
mkdir "$work/pixel-home"
(
 cd "$work/pixel-home"; HOME="$work/pixel-home" XDG_CONFIG_HOME="$work/pixel-home" MESA_SHADER_CACHE_DISABLE=true "${runner[@]}" timeout 30 "$work/verify-twigl-native" "$module" "$data" "$work/pixel/gradient.effect" "$work/pixel/feedback.effect"
) >"$work/pixel.log" 2>&1 || { grep -E 'TWIGL_NATIVE|compile=|error:' "$work/pixel.log"; tail -25 "$work/pixel.log"; exit 1; }
grep -E 'Loading up OpenGL on adapter|^TWIGL_NATIVE' "$work/pixel.log"
