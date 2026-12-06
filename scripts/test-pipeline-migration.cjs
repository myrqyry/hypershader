'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {spawnSync}=require('node:child_process');
const repo=path.join(__dirname,'..'),cli=path.join(repo,'tools/shader-builder/native_cli.cjs');
const source=fs.readFileSync(path.join(repo,'data/shaders/tests/baked_pass_graph.effect'),'utf8');
const run=(op,input)=>spawnSync(process.execPath,[cli,op],{input,encoding:'utf8'});
function migrate(s){const r=run('pipeline-decompile',s);assert.equal(r.status,0,r.stderr);return JSON.parse(r.stdout);}
const result=migrate(source);
assert.equal(result.version,1);assert.equal(result.kind,'pipeline');
assert.equal(result.passes.length,2);
assert.equal(result.passes[0].bake,true);
assert.equal(result.passes[0].format,'rgba16f');
assert.deepEqual(result.passes[0].size,{divisor:2});
assert.deepEqual(result.passes[1].reads,[{pass:'field',frame:'current'},{pass:'field',frame:'previous'}]);
assert.match(result.passes[1].body,/hs_pass_field.Sample\(textureSampler/);
assert.match(result.draw.body,/hs_pass_live.Sample\(textureSampler/);
function compile(p){const r=run('pipeline-compile',JSON.stringify(p));assert.equal(r.status,0,r.stderr);return r.stdout;}
assert.equal(compile(migrate(compile(result))),compile(result));
const glow=JSON.parse(fs.readFileSync(path.join(repo,'tools/shader-builder/examples/persistent-glow.pipeline.json')));
assert.equal(compile(migrate(compile(glow))),compile(glow));
const ordered=fs.readFileSync(path.join(repo,'data/shaders/tests/ordered_pass_graph.effect'),'utf8');
const three=migrate(ordered);
assert.deepEqual(three.passes.map(x=>x.id),['integrate','diffuse','resolve']);
assert.equal(three.parameters[0].label,'Output Gain');
assert.deepEqual(three.passes[0].reads,[{pass:'integrate',frame:'previous'},{pass:'resolve',frame:'previous'}]);
assert.match(three.passes[0].body,/hs_pass_resolve_previous.Sample/);
assert.equal(compile(migrate(compile(three))),compile(three));
function bad(s,re){const r=run('pipeline-decompile',s);assert.notEqual(r.status,0);assert.equal(r.stdout,'');assert.match(r.stderr,re);}
bad(source+'\nuniform float unknown;\n',/uniform|parameter/i);
// Reject aliases that could capture an existing local or undeclared name.
bad(source.replace('float4 c=hs_pass_field.Sample','float textureSampler=0.5; float4 c=hs_pass_field.Sample'),/sampler|collision/i);
bad(source.replace('return hs_pass_live.Sample(linearSampler,v.uv);','return hs_pass_live.Sample(textureSampler,v.uv);'),/sampler|uniform/i);
bad(source.replace('uniform int hs_graph_frame;',''),/uniform|undeclared/i);
bad(source.replace('uniform texture2d hs_pass_field;','uniform texture2d hs_pass_field; // @label "Unsupported"'),/annotation/i);
bad(source.replace('AddressU=Clamp','AddressU=Wrap'),/sampler/i);
bad(source.replace('o.uv=v.uv','o.uv=v.uv*2.0'),/vertex/i);
bad(source.replace('hs_pass_live_order = 1','hs_pass_live_order = 2'),/order/i);
bad(source.replace('hs_pass_live_previous;','hs_pass_other_previous;'),/resource|uniform/i);
bad(source.replace('pixel_shader=PSLive(v);','pixel_shader=PSField(v);'),/unused|duplicate/i);
bad(source+'\nfloat hidden(float x) {return x;}\n',/unsupported|unused/i);
assert.equal(migrate(source.replace('return hs_pass_live.Sample(linearSampler,v.uv);','return hs_pass_live.Sample(linearSampler,v.uv); /* } */')).passes.length,2);
bad(fs.readFileSync(path.join(repo,'data/shaders/root/filter.baked_etched_glass.effect'),'utf8'),/unsupported|annotation|function/i);
const fixed=source.replace('hs_pass_field_format = 1','hs_pass_field_format = 2').replace('uniform int hs_pass_field_divisor = 2;','uniform int hs_pass_field_width = 37;\nuniform int hs_pass_field_height = 160;\nuniform float3 hs_pass_field_resolution;\nuniform float3 hs_resolution;')
 .replace('v.uv.y,-0.5,1.5','v.uv.y,length(hs_resolution.xy-float2(37,160))<0.01?-123.4567:0,65535.0')
 .replace('abs(c.b+0.5)<0.01 && abs(c.a-1.5)<0.01','abs(c.b+123.4567)<0.0001 && c.a==65535.0 && length(hs_pass_field_resolution.xy-float2(37,160))<0.01');
const fixedDoc=migrate(fixed);
assert.deepEqual(fixedDoc.passes[0].size,{width:37,height:160});
assert.equal(fixedDoc.passes[0].format,'rgba32f');
assert.equal(compile(migrate(compile(fixedDoc))),compile(fixedDoc));
if(process.env.HS_MIGRATION_FIXTURE_DIR){
 for(const [name,code] of [['baked',source],['fixed',fixed],['ordered',ordered],['glow',compile(glow)]]){
    fs.writeFileSync(path.join(process.env.HS_MIGRATION_FIXTURE_DIR,name+'-original.effect'),code);
    fs.writeFileSync(path.join(process.env.HS_MIGRATION_FIXTURE_DIR,name+'-converted.effect'),compile(migrate(code)));
 }
}
console.log('PASS conservative native effect conversion and exact canonical round trips');
