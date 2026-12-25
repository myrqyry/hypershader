'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
const {analyze,evaluate}=require('../tools/shader-builder/engine/pass_analysis.cjs');
const root=path.join(__dirname,'../tools/shader-builder/examples');
const source=JSON.parse(fs.readFileSync(path.join(root,'pbr-lab.pipeline.json')));
const {ir,generated}=prepare(source,root);
const {functions}=analyze(ir.modules);
// Integer powers in the optical BRDF must retain the GPU-safe
// multiplication form even when a caller compiles the JSON directly.
assert.doesNotMatch(generated.effect,/\bpow\s*\(/,'canonical PBR must not emit pow for integer powers');
function run(name,args){
 const r=evaluate(functions,name,args);
 assert.ok(r.finite,JSON.stringify(r.events));return r.value;
}
const near=(a,b,tol=2e-5)=>assert.ok(Math.abs(a-b)<=tol*Math.max(1,Math.abs(b)),a+' != '+b);
const clamp=x=>Math.max(0,Math.min(1,x));
function reference(color,metal,rough,l,v,h,q){
 metal=clamp(metal);rough=Math.max(.12,clamp(rough));
 const a2=rough**4,den=1-h*h+h*h*a2;
 const D=a2/(Math.PI*den*den);
 const V=.5/Math.max(l*Math.sqrt(v*v*(1-a2)+a2)+v*Math.sqrt(l*l*(1-a2)+a2),1e-6);
 return color.map(c=>{
  const f0=.04+(clamp(c)-.04)*metal,F=f0+(1-f0)*(1-q)**5;
  return (1-metal)*(1-F)*clamp(c)/Math.PI+D*V*F;
 });
}
function coatRef(color,metal,rough,l,v,h,q,coat){
 const base=reference(color,metal,rough,l,v,h,q);
 const clear=reference([0,0,0],0,.2,l,v,h,q)[0];
 const F=x=>.04+.96*(1-x)**5;
 return base.map(c=>c*(1-coat*F(l))*(1-coat*F(v))+coat*clear);
}
const color=[.75,.32,.12];
for(const m of [0,.4,1])for(const r of [.12,.4,1])for(const l of [.1,.5,1]){
 const v=.8;
 // h and q are distinct in general; use consistent vector construction.
 const hx=(Math.sqrt(1-l*l)+Math.sqrt(1-v*v)),hz=l+v,len=Math.hypot(hx,hz);
 const nh=hz/len,vh=(hx*Math.sqrt(1-v*v)+hz*v)/len;
 const args=[color,m,r,l,v,nh,vh],actual=run('lib_pbr_base',args);
 reference(...args).forEach((x,i)=>near(actual[i],x,.001));
 const swapped=run('lib_pbr_base',[color,m,r,v,l,nh,vh]);actual.forEach((x,i)=>near(x,swapped[i]));
 for(const c of [0,.5,1]){
  const coated=run('lib_pbr_coated',[...args,c]);
  coatRef(...args,c).forEach((x,i)=>near(coated[i],x,.001));
  if(c===0)assert.deepEqual(coated,actual);
 }
}
assert.ok(run('lib_pbr_base',[[0,0,0],1,.3,.5,.5,1,1]).every(x=>x===0));
assert.ok(run('lib_pbr_coated',[color,0,0,0,0,1,1,1]).every(Number.isFinite));
// Exact domain endpoints and clamped out-of-range Fresnel inputs.
for(const q of [-1,0,.25,.5,1,2]){
 const expected=color.map(c=>c+(1-c)*(1-clamp(q))**5);
 run('lib_pbr_fresnel',[color,q]).forEach((x,i)=>near(x,expected[i]));
 near(run('lib_pbr_coat_f',[q]),.04+.96*(1-clamp(q))**5);
}
for(const r of [-1,.12,.5,1,2])near(run('lib_pbr_alpha2',[r]),Math.max(.12,clamp(r))**4);
// White furnace numerical integration for the uncoated base at normal view.
// Uniform midpoint sampling in cos(theta), azimuth-independent at N=V.
let maxEnergy=0;
for(const m of [0,.5,1])for(const rough of [.12,.35,.7,1]){
 let sum=0;const count=8192;
 for(let i=0;i<count;i++){
  const l=(i+.5)/count,h=Math.sqrt((1+l)/2);
  sum+=reference([1,1,1],m,rough,l,1,h,h)[0]*l*2*Math.PI/count;
 }
 assert.ok(sum<=1.02,'white furnace energy '+sum);maxEnergy=Math.max(maxEnergy,sum);
 // Sparse actual evaluator samples ensure reference agreement in this domain.
 for(const l of [.01,.25,.75,.99]){
  const h=Math.sqrt((1+l)/2),args=[[1,1,1],m,rough,l,1,h,h];
  near(run('lib_pbr_base',args)[0],reference(...args)[0],.001);
 }
}
const pixels=[];
for(let y=0;y<8;y++)for(let x=0;x<8;x++){
 const uv=[(x+.5)/8,(y+.5)/8],rgb=run('lib_pbr_preview',[uv]);
 assert.ok(rgb.every(v=>v>=0&&v<=1));pixels.push(...rgb.map(v=>Math.round(v*255)),255);
}
assert.ok(new Set(pixels).size>20);
if(process.env.HS_PBR_FIXTURE_DIR){
 fs.writeFileSync(path.join(process.env.HS_PBR_FIXTURE_DIR,'pbr.effect'),generated.effect);
 fs.writeFileSync(path.join(process.env.HS_PBR_FIXTURE_DIR,'pbr.rgba'),Buffer.from(pixels));
}
console.log('PASS independent BRDF reference, reciprocity, coat endpoints, finite grazing, white furnace max='+maxEnergy.toFixed(6));
