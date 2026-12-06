'use strict';
const assert=require('node:assert/strict');
const {spawnSync}=require('node:child_process');
const path=require('node:path');
const fs=require('node:fs');
const cli=path.join(__dirname,'../tools/shader-builder/native_cli.cjs');
const doc={version:1,kind:'pipeline',parameters:[{name:'gain',type:'float',default:1,min:0,max:1,step:.01}],passes:[
 {id:'field',size:{width:37,height:160},format:'rgba32f',bake:true,reads:[],body:'return float4(0.2+v.uv.x, v.uv.y, -123.4567, 65535.0);'},
 {id:'resolve',size:{divisor:2},format:'rgba16f',reads:[{pass:'field',frame:'current'},{pass:'resolve',frame:'previous'}],body:'float4 c = hs_pass_field.Sample(dataSampler,v.uv); float4 old = hs_pass_resolve_previous.Sample(dataSampler,v.uv); bool ok = abs(c.b+123.4567)<0.0001 && c.a==65535.0 && length(hs_pass_field_resolution.xy-float2(37,160))<0.01 && (hs_graph_frame==0 ? old.g==0.0 : abs(old.g-(hs_graph_frame%2==0?1.0:0.0))<0.01); return float4(c.r, hs_graph_frame % 2 == 0 ? 0.0 : 1.0, ok ? 0.0 : 1.0, 1.0);'}
],draw:{reads:[{pass:'resolve',frame:'current'}],body:'float4 c=hs_pass_resolve.Sample(dataSampler,v.uv); return float4(c.r*gain,c.g,c.b,1.0);'}};
function run(op,data){return spawnSync(process.execPath,[cli,op],{input:JSON.stringify(data),encoding:'utf8'});}
function valid(op,data){const r=run(op,data);assert.equal(r.status,0,r.stderr);return r.stdout;}
function bad(fn,re){const x=structuredClone(doc);fn(x);for(const op of ['pipeline-check','pipeline-compile']){const r=run(op,x);assert.notEqual(r.status,0);assert.equal(r.stdout,'');assert.match(r.stderr,re);}}
const ir=JSON.parse(valid('pipeline-check',doc));
assert.equal(ir.passes[0].order,0);
assert.equal(ir.passes[1].order,1);
assert.equal(ir.passes[1].bake,false);
const effect=valid('pipeline-compile',doc);
assert.equal(effect,valid('pipeline-compile',doc));
assert.match(effect,/hs_pass_field_width = 37;/);
assert.match(effect,/hs_pass_field_format = 2;/);
assert.match(effect,/hs_pass_field_bake = 1;/);
assert.match(effect,/hs_pass_resolve_divisor = 2;/);
assert.match(effect,/technique Pass_field/);
assert.match(effect,/technique Draw/);
bad(x=>x.passes[0].id='bad_previous',/reserved/i);
bad(x=>x.passes[0].id='draw',/reserved/i);
bad(x=>x.passes[0].id='final',/reserved/i);
bad(x=>x.passes[1].id='field',/duplicate/i);
bad(x=>x.passes[0].size={width:37},/size|height/i);
bad(x=>x.passes[0].size={width:37,height:160,divisor:2},/size/i);
bad(x=>x.passes[0].size.width=8193,/size|width/i);
bad(x=>x.passes[1].format='rgba64f',/format/i);
bad(x=>x.passes[1].reads[0].pass='missing',/unknown/i);
bad(x=>x.passes[1].reads[1].frame='current',/current|order/i);
bad(x=>x.passes[1].reads=[],/undeclared/i);
bad(x=>x.passes[0].body='return float4(hs_time,0,0,1);',/baked/i);
bad(x=>x.passes[0].body='return float4(gain,0,0,1);',/baked/i);
bad(x=>x.passes[0].body='return image.Sample(dataSampler,v.uv);',/baked/i);
bad(x=>x.passes[0].reads=[{pass:'resolve',frame:'previous'}],/baked/i);
bad(x=>x.draw.body='return float4(1,1,1,1); } technique Evil {',/brace/i);
bad(x=>x.draw.body='#include "bad"\nreturn float4(1,1,1,1);',/preprocessor/i);
bad(x=>x.parameters[0].name='hs_time',/reserved/i);
bad(x=>x.parameters[0].name='return',/reserved/i);
bad(x=>x.parameters[0].default=3,/range/i);
bad(x=>x.draw.extra=1,/unknown/i);
const example=JSON.parse(fs.readFileSync(path.join(__dirname,'../tools/shader-builder/examples/persistent-glow.pipeline.json'),'utf8'));
const exampleEffect=valid('pipeline-compile',example);
assert.match(exampleEffect,/technique Pass_trail/);
assert.match(exampleEffect,/technique Pass_blur/);
if(process.env.HS_PIPELINE_FIXTURE_DIR){
 const out=process.env.HS_PIPELINE_FIXTURE_DIR;
 fs.writeFileSync(path.join(out,'pipeline.effect'),effect);
 fs.writeFileSync(path.join(out,'persistent-glow.effect'),exampleEffect);
 const changed=structuredClone(doc);changed.passes[0].body=changed.passes[0].body.replace('0.2+','0.5+');
 fs.writeFileSync(path.join(out,'pipeline-changed.effect'),valid('pipeline-compile',changed));
 const reference=structuredClone(doc);reference.passes[0].bake=false;
 fs.writeFileSync(path.join(out,'pipeline-reference.effect'),valid('pipeline-compile',reference));
}
console.log('PASS declarative pass IR, deterministic native emission and invalid contract rejection');
