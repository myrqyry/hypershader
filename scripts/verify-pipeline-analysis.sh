#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-material-analysis.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders" "$work/home" "$work/config"
cp -a "$repo/data/locale" "$work/data/"
node "$repo/scripts/test-pipeline-analysis.cjs"
node "$repo/scripts/test-pipeline-differentiation.cjs"
node "$repo/scripts/test-pipeline-derivative-emission.cjs"
node "$repo/scripts/test-pipeline-expression-graph.cjs"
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
const {differentiate}=require(path.join(repo,'tools/shader-builder/engine/pass_differentiation.cjs'));
const gradient=prepare(JSON.parse(fs.readFileSync(path.join(root,'gradient-lab.pipeline.json'))),root);
const g=analyze(gradient.ir.modules);const pixels=[];
for(let y=0;y<8;y++)for(let x=0;x<8;x++){
 const uv=[(x+.5)/8,(y+.5)/8];
 const result=differentiate(g.functions,'lib_height',[uv],'uv');
 const [dx,dy]=result.jacobian[0];
 const channels=[.5+dx*.25,.5+dy*.25,.5+result.value];
 if(!channels.every(v=>v>=0&&v<=1))throw Error('gradient encoding outside range');
 pixels.push(...channels.map(v=>Math.round(v*255)),255);
}
fs.writeFileSync(path.join(work,'gradient.rgba'),Buffer.from(pixels));
fs.writeFileSync(path.join(work,'data/shaders/gradient.effect'),gradient.generated.effect);
const analyticSource=JSON.parse(fs.readFileSync(path.join(root,'analytic-gradient-lab.pipeline.json')));
const analytic=prepare(analyticSource,root);
fs.writeFileSync(path.join(work,'data/shaders/analytic.effect'),analytic.generated.effect);
const {graph,editGraph}=require(path.join(repo,'tools/shader-builder/engine/pass_expression_graph.cjs'));
const eg=graph(analyticSource,root,'lib_height');
const coefficient=eg.nodes.find(n=>n.kind==='literal'&&n.text==='0.25');
if(!coefficient)throw Error('missing editable height coefficient');
const edited=editGraph(analyticSource,root,'lib_height',eg.revision,{node:coefficient.id,value:'0.2'});
const editedBundle=prepare(edited.source,root);
if(editedBundle.generated.buildKey===analytic.generated.buildKey)throw Error('edit did not change artifact');
const editedFns=analyze(editedBundle.ir.modules).functions,editedPixels=[];
for(let y=0;y<8;y++)for(let x=0;x<8;x++){
 const uv=[(x+.5)/8,(y+.5)/8];
 const r=differentiate(editedFns,'lib_height',[uv],'uv');
 const [dx,dy]=r.jacobian[0];
 const channels=[.5+dx*.25,.5+dy*.25,.5+r.value];
 if(!channels.every(v=>v>=0&&v<=1))throw Error('edited gradient encoding outside range');
 editedPixels.push(...channels.map(v=>Math.round(v*255)),255);
}
const editedBytes=Buffer.from(editedPixels);
if(editedBytes.equals(Buffer.from(pixels)))throw Error('edit has no observable effect');
fs.writeFileSync(path.join(work,'edited.rgba'),editedBytes);
fs.writeFileSync(path.join(work,'data/shaders/edited.effect'),editedBundle.generated.effect);

console.log('DERIVATIVE_TEMPORARIES '+JSON.stringify(analytic.generated.sourceMap.derivatives));
const vector=prepare(JSON.parse(fs.readFileSync(path.join(root,'vector-gradient-lab.pipeline.json'))),root);
const vf=analyze(vector.ir.modules).functions,vectorPixels=[];
for(let y=0;y<8;y++)for(let x=0;x<8;x++){
 const uv=[(x+.5)/8,(y+.5)/8],args=[uv,1.3];
 const g=differentiate(vf,'lib_vector_field',args,'uv').jacobian[0];
 const s=differentiate(vf,'lib_vector_field',args,'scale').jacobian[1][0];
 const channels=[.5+g[0]*.25,.5+g[1]*.25,.5+s*.25];
 if(!channels.every(v=>v>=0&&v<=1))throw Error('vector gradient encoding outside range');
 vectorPixels.push(...channels.map(v=>Math.round(v*255)),255);
}
fs.writeFileSync(path.join(work,'vector.rgba'),Buffer.from(vectorPixels));
fs.writeFileSync(path.join(work,'data/shaders/vector.effect'),vector.generated.effect);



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

"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/gradient.effect" "$work/gradient.rgba" >"$work/gradient.log" 2>&1 || { tail -90 "$work/gradient.log"; exit 1; }
grep '^MATERIAL_COMPARE' "$work/gradient.log" | sed 's/^MATERIAL_COMPARE/GRADIENT_COMPARE/'

"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/analytic.effect" "$work/gradient.rgba" >"$work/analytic.log" 2>&1 || { tail -90 "$work/analytic.log"; exit 1; }
grep '^MATERIAL_COMPARE' "$work/analytic.log" | sed 's/^MATERIAL_COMPARE/ANALYTIC_GPU_COMPARE/'

"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/vector.effect" "$work/vector.rgba" >"$work/vector.log" 2>&1 || { tail -90 "$work/vector.log"; exit 1; }
grep '^MATERIAL_COMPARE' "$work/vector.log" | sed 's/^MATERIAL_COMPARE/VECTOR_GPU_COMPARE/'

"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/edited.effect" "$work/edited.rgba" >"$work/edited.log" 2>&1 || { tail -90 "$work/edited.log"; exit 1; }
grep '^MATERIAL_COMPARE' "$work/edited.log" | sed 's/^MATERIAL_COMPARE/EDITED_GPU_COMPARE/'
