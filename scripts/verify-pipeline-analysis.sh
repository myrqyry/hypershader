#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-material-analysis.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders" "$work/home" "$work/config"
cp -a "$repo/data/locale" "$work/data/"
node "$repo/scripts/test-pipeline-analysis.cjs"
node - "$repo" "$work" <<'JS'
const fs=require('fs'),path=require('path');const [repo,work]=process.argv.slice(2);
const {prepare}=require(path.join(repo,'tools/shader-builder/engine/pass_modules.cjs'));
const {analyze,evaluate}=require(path.join(repo,'tools/shader-builder/engine/pass_analysis.cjs'));
const root=path.join(repo,'tools/shader-builder/examples');
const {ir,generated}=prepare(JSON.parse(fs.readFileSync(path.join(root,'material-lab.pipeline.json'))),root);
const a=analyze(ir.modules);const values=[];
for(let y=0;y<8;y++)for(let x=0;x<8;x++){
 const r=evaluate(a.functions,'lib_material',[[(x+.5)/8,(y+.5)/8]]);
 if(!r.finite)throw Error(JSON.stringify(r.events));values.push(...r.value.map(v=>Math.round(v*255)),255);
}
fs.writeFileSync(path.join(work,'expected.rgba'),Buffer.from(values));
fs.writeFileSync(path.join(work,'data/shaders/material.effect'),generated.effect);
JS
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pipeline-material.cpp" -o "$work/probe" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then
 runner=(timeout 45)
else
 export LIBGL_ALWAYS_SOFTWARE=1
 runner=(xvfb-run -a timeout 45)
fi
"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/material.effect" "$work/expected.rgba" >"$work/log" 2>&1 || { tail -90 "$work/log"; exit 1; }
grep '^info: Loading up OpenGL on adapter' "$work/log"
grep '^MATERIAL_COMPARE' "$work/log"
