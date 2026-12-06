'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
const {diagnose}=require('../tools/shader-builder/engine/pass_diagnostics.cjs');
const root=fs.mkdtempSync(path.join(os.tmpdir(),'hs-emission-'));
try {
 const fn=(name,returns,parameters,expression)=>({name,returns,parameters:parameters.map(([name,type])=>({name,type})),expression});
 const functions=[
 fn('lib_square','float',[['x','float']],'x*x'),
 fn('lib_d_existing','float',[['x','float']],'x'),
 fn('lib_height','float',[['uv','float2']],'lib_square(uv.x)+sin(uv.y)*0.5'),
 fn('lib_vector','float3',[['uv','float2']],'float3(uv.x*uv.y,uv.y*uv.y,exp(uv.x))'),
 fn('lib_bad','float',[['x','float']],'floor(x)'),
 fn('lib_branch','float',[['x','float']],'x>0.0?x:-x'),
 fn('lib_integer','float',[['x','float']],'x+1/2')];
 const save=()=>fs.writeFileSync(path.join(root,'math.json'),JSON.stringify({version:1,kind:'module',functions}));save();
 const source={version:1,kind:'pipeline',imports:['math.json'],derivatives:[{name:'lib_d_height',function:'lib_height',parameter:'uv'},{name:'lib_d_vector',function:'lib_vector',parameter:'uv',component:1}],passes:[{id:'p',size:{divisor:1},format:'rgba16f',reads:[],body:'return float4(lib_d_height(v.uv),lib_d_vector(v.uv).x,1.0);'}],draw:{reads:[{pass:'p',frame:'current'}],body:'return hs_pass_p.Sample(dataSampler,v.uv);'}};
 const first=prepare(source,root),b=first.generated;
 assert.match(b.effect,/float2 lib_d_height\(float2 hs_ad_a0\)/);
 assert.match(b.effect,/float2 lib_d_vector\(float2 hs_ad_a0\)/);
 assert.equal(b.sourceMap.derivatives.length,2);
 assert.equal(b.sourceMap.derivatives[0].pointer,'/derivatives/0');
 assert.equal(b.sourceMap.derivatives[0].function,'lib_d_height');
 assert.equal(b.effect,prepare(source,root).generated.effect);
 const generated=b.effect.split('float2 lib_d_height(')[1].split('float2 lib_d_vector(')[0];
 const assignments=[...generated.matchAll(/float (hs_ad_t\d+) = (.*);/g)];
 assert.ok(assignments.length>0);
 assert.equal(new Set(assignments.map(x=>x[2])).size,assignments.length);
 for(const [whole,id] of assignments)assert.ok(new RegExp('\\b'+id+'\\b').test(generated.slice(generated.indexOf(whole)+whole.length)),'unused temporary '+id);

 assert.deepEqual(first.ir.derivatives,source.derivatives);
 const line=b.sourceMap.derivatives[0].start+2;
 const diag=diagnose(b,'FAIL: native OBS effect compilation /tmp/test.effect ('+line+', 1): unexpected token',1).diagnostics[0];
 assert.equal(diag.pointer,'/derivatives/0');assert.equal(diag.bodyLine,null);assert.equal(diag.generatedFunction,'lib_d_height');
 const {inspect}=require('../tools/shader-builder/engine/pass_analysis.cjs');
 assert.deepEqual(inspect(first.ir,b,1920,1080,4).derivatives,source.derivatives);
 const no=structuredClone(source);delete no.derivatives;
 assert.notEqual(b.buildKey,prepare(no,root).generated.buildKey);
 functions[0].expression='x*x*2.0';save();
 assert.notEqual(b.buildKey,prepare(source,root).generated.buildKey);
 function bad(edit,re){const x=structuredClone(source);edit(x.derivatives);assert.throws(()=>prepare(x,root),re);}
 bad(x=>x[0].name='lib_d_existing',/duplicate/i);
 bad(x=>x[1].name=x[0].name,/duplicate/i);
 bad(x=>x[0].name='bad',/name/i);
 bad(x=>x[0].function='lib_missing',/function/i);
 bad(x=>x[0].parameter='bad',/parameter/i);
 bad(x=>delete x[1].component,/component/i);
 bad(x=>x[1].component=3,/component/i);
 bad(x=>x[0].component=null,/component/i);
 bad(x=>x[0]={name:'lib_d_bad',function:'lib_bad',parameter:'x'},/unsupported/i);
 bad(x=>x[0]={name:'lib_d_bad',function:'lib_branch',parameter:'x'},/unsupported/i);
 bad(x=>x[0]={name:'lib_d_bad',function:'lib_integer',parameter:'x'},/unsupported/i);
 bad(x=>x[0].extra=1,/unknown/i);
 console.log('PASS deterministic derivative emission, typed signature, source map, invalidation and strict unsupported-operation rejection');
} finally {fs.rmSync(root,{recursive:true,force:true});}
