'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
const {analyze,evaluate}=require('../tools/shader-builder/engine/pass_analysis.cjs');
const root=path.join(__dirname,'../tools/shader-builder/examples');
const source=JSON.parse(fs.readFileSync(path.join(root,'layered-material-lab.pipeline.json')));
const {ir,generated}=prepare(source,root);
const {functions}=analyze(ir.modules);
const run=(name,args)=>{const r=evaluate(functions,name,args);assert.ok(r.finite,JSON.stringify(r.events));return r.value;};
const clamp=x=>Math.min(1,Math.max(0,x));
const near=(a,b)=>a.forEach((v,i)=>assert.ok(Math.abs(v-b[i])<2e-5,JSON.stringify({a,b})));
const modes={
 normal:(a,b)=>b, add:(a,b)=>clamp(a+b), multiply:(a,b)=>a*b,
 screen:(a,b)=>1-(1-a)*(1-b), overlay:(a,b)=>a<.5?2*a*b:1-2*(1-a)*(1-b),
 subtract:(a,b)=>clamp(a-b), difference:(a,b)=>Math.abs(a-b)
};
const blend=(a,b,w,mode)=>a.map((v,i)=>clamp(v)+(modes[mode](clamp(v),clamp(b[i]))-clamp(v))*clamp(w));
for(const mode of Object.keys(modes))for(const opacity of [-1,0,.3,1,2]){
 const a=[.2,.5,.8],b=[.9,.3,.4];
 near(run('lib_layer_'+mode,[a,b,opacity]),blend(a,b,opacity,mode));
 near(run('lib_layer_'+mode,[[-.4,1.2,.5],[1.2,-.2,.5],opacity]),blend([-.4,1.2,.5],[1.2,-.2,.5],opacity,mode));
}
const a=[.2,.5,.8],b=[.9,.3,.4],c=[.2,.8,.6];
const first=run('lib_layer_screen',[run('lib_layer_multiply',[a,b,.7]),c,.8]);
const second=run('lib_layer_multiply',[run('lib_layer_screen',[a,c,.8]),b,.7]);
assert.notDeepEqual(first,second);
const pixels=[];
for(let y=0;y<8;y++)for(let x=0;x<8;x++){
 const uv=[(x+.5)/8,(y+.5)/8];
 const rgb=run('lib_layer_preview',[uv]);
 const base=[.12,.24,.36],gradient=[uv[0],.3,1-uv[0]],rim=uv[1]**2;
 const expected=blend(blend(blend(base,gradient,.65,'normal'),[.5,.8,.3],.5,'multiply'),[.8,.4,.2],rim,'screen');
 near(rgb,expected);pixels.push(...expected.map(v=>Math.round(v*255)),255);
}
if(process.env.HS_LAYER_FIXTURE_DIR){
 fs.writeFileSync(path.join(process.env.HS_LAYER_FIXTURE_DIR,'layer.effect'),generated.effect);
 fs.writeFileSync(path.join(process.env.HS_LAYER_FIXTURE_DIR,'layer.rgba'),Buffer.from(pixels));
}
const sphere=prepare(JSON.parse(fs.readFileSync(path.join(root,'layered-pbr-sphere.pipeline.json'))),root).generated.effect;
const packaged=fs.readFileSync(path.join(__dirname,'../data/shaders/root/filter.layered_material_sphere.effect'),'utf8');
assert.equal(packaged.split('\n').slice(2).join('\n').trimEnd(),sphere.trimEnd(),'packaged shader must match canonical pipeline');
assert.doesNotMatch(sphere,/\bpow\s*\(/,'canonical layered sphere must use GPU-safe multiplication');
console.log('PASS seven SDR blend modes, bounds, opacity, order, 64 independent swatches');

// A portable stack is data only; layer names never enter shader source.
const {validateMaterialStack,compileMaterialStack}=require('../tools/shader-builder/engine/material_stack.cjs');
const portable=JSON.parse(fs.readFileSync(path.join(root,'material-stack.json')));
assert.deepEqual(validateMaterialStack(portable),portable);
const portablePipeline=compileMaterialStack(portable);
assert.equal(portablePipeline.passes.length,1);
assert.equal(portablePipeline.parameters.length,6);
assert.ok(portablePipeline.passes[0].body.includes('audio_envelope'));
assert.ok(!portablePipeline.passes[0].body.includes('lib_layer_difference'));
assert.ok(!portablePipeline.passes[0].body.includes('Warm gradient'));
const portableArtifact=prepare(portablePipeline,root);
assert.ok(portableArtifact.generated.effect.includes('lib_layer_overlay'));
for(const change of [
 s=>s.layers.push(...Array(8).fill(s.layers[0])),
 s=>s.layers[0].opacity=NaN,
 s=>s.layers[0].mode='invalid',
 s=>s.layers[0].mask='texture;code',
 s=>s.layers[0].color=[1,0,2],
 s=>s.layers[0].extra='unknown',
 s=>s.base=[0,0],
 s=>s.version=2,
]){const s=structuredClone(portable);change(s);assert.throws(()=>compileMaterialStack(s));}
const empty={...portable,layers:[]};
assert.equal(compileMaterialStack(empty).parameters.length,0);
const reordered=structuredClone(portable);reordered.layers.reverse();
assert.notEqual(compileMaterialStack(reordered).passes[0].body,portablePipeline.passes[0].body);
console.log('PASS portable stack validation, order, disabled layers, audio mapping and one-pass compilation');
if(process.env.HS_LAYER_FIXTURE_DIR){
 const fixturePipeline=structuredClone(portablePipeline);
 fixturePipeline.passes[0].size={width:8,height:8};
 const pixelBytes=[];
 for(let y=0;y<8;y++)for(let x=0;x<8;x++){
  const u=(x+.5)/8,v=(y+.5)/8,r=Math.min(1,4*((u-.5)**2+(v-.5)**2));
  const masks={uniform:1,vertical:v,rim:(1-Math.sqrt(1-r))**2,grain:.5+.5*Math.sin(u*64)*Math.sin(v*64)};
  let rgb=portable.base;
  for(const l of portable.layers)if(l.enabled)rgb=blend(rgb,l.color,l.opacity*masks[l.mask]*(1-l.audio),l.mode);
  pixelBytes.push(...rgb.map(v=>Math.round(v*255)),255);
 }
 const {generated}=prepare(fixturePipeline,root);
 fs.writeFileSync(path.join(process.env.HS_LAYER_FIXTURE_DIR,'portable.effect'),generated.effect);
 fs.writeFileSync(path.join(process.env.HS_LAYER_FIXTURE_DIR,'portable.rgba'),Buffer.from(pixelBytes));
}
const filtered=compileMaterialStack(portable,{target:'filter'});
assert.ok(filtered.parameters.some(p=>p.name==='stack_mix'));
assert.match(filtered.passes[0].body,/src\.rgb\/src\.a/);
assert.match(filtered.passes[0].body,/src\.a/);
assert.throws(()=>compileMaterialStack(portable,{target:'invalid'}));
assert.ok(prepare(filtered,root).generated.effect.includes('stack_mix'));
if(process.env.HS_LAYER_FIXTURE_DIR){
 fs.writeFileSync(path.join(process.env.HS_LAYER_FIXTURE_DIR,'portable-filter.effect'),prepare(filtered,root).generated.effect);
}
const emptyFilter=compileMaterialStack(empty,{target:'filter'});
assert.match(emptyFilter.passes[0].body,/return src;/);
assert.doesNotMatch(emptyFilter.passes[0].body,/src\.rgb\/src\.a/);
const {spawnSync}=require('node:child_process');
const cli=path.join(__dirname,'compile-material-stack.cjs');
const cliRun=(args)=>spawnSync(process.execPath,[cli,...args],{input:JSON.stringify(portable),encoding:'utf8'});
const cliFilter=cliRun(['--filter','--pipeline']);
assert.equal(cliFilter.status,0,cliFilter.stderr);
assert.deepEqual(JSON.parse(cliFilter.stdout),filtered);
assert.equal(cliRun(['--filter','--effect']).status,0);
assert.notEqual(cliRun(['--filter','--filter']).status,0);
assert.notEqual(cliRun(['--unknown']).status,0);
