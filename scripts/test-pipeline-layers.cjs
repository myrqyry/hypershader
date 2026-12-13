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
console.log('PASS seven SDR blend modes, bounds, opacity, order, 64 independent swatches');
