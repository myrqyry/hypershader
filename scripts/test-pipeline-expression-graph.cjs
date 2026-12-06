'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {spawnSync}=require('node:child_process');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
const root=fs.mkdtempSync(path.join(os.tmpdir(),'hs-expression-'));
try{
 const mod={version:1,kind:'module',functions:[
 {name:'lib_height',returns:'float',parameters:[{name:'uv',type:'float2'}],expression:'uv.x*0.5 + uv.y*0.25'},
 {name:'lib_other',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x*x'}]};
 const file=path.join(root,'math.json'),original=JSON.stringify(mod);fs.writeFileSync(file,original);
 const source={version:1,kind:'pipeline',imports:['math.json'],passes:[{id:'p',size:{divisor:1},format:'rgba16f',reads:[],body:'return float4(lib_height(v.uv),0,0,1);'}],draw:{reads:[{pass:'p',frame:'current'}],body:'return hs_pass_p.Sample(dataSampler,v.uv);'}};
 const cli=path.join(__dirname,'../tools/shader-builder/native_cli.cjs');
 const run=(op,req)=>spawnSync(process.execPath,[cli,op,'--root',root],{input:JSON.stringify(req),encoding:'utf8'});
 const get=(op,req)=>{const r=run(op,req);assert.equal(r.status,0,r.stderr);return JSON.parse(r.stdout);};
 const graph=doc=>get('pipeline-expression-graph',{source:doc,function:'lib_height'});
 const g=graph(source);
 assert.equal(g.nodes.length,9);assert.equal(g.edges.length,8);assert.equal(g.nodes[0].kind,'binary');
 assert.equal(g.nodes[0].type,'float');assert.equal(g.nodes.find(n=>n.id==='0.0.1').text,'0.5');
 const change=(doc,g,edit)=>get('pipeline-expression-edit',{source:doc,function:'lib_height',revision:g.revision,edit});
 const one=change(source,g,{node:'0.0.1',value:'0.75'});
 assert.match(one.expression,/0\.75/);assert.equal(one.source.expressionOverrides.length,1);
 assert.equal(fs.readFileSync(file,'utf8'),original);
 assert.notEqual(prepare(one.source,root).generated.buildKey,prepare(source,root).generated.buildKey);
 // Qt serializes JSON objects in key order. Reordering fields is not an edit.
 const sorted=x=>Array.isArray(x)?x.map(sorted):x&&typeof x==='object'?Object.fromEntries(Object.keys(x).sort().map(k=>[k,sorted(x[k])])):x;
 assert.equal(graph(sorted(one.source)).revision,one.revision);
 const {prepareCached}=require('../tools/shader-builder/engine/pass_cache.cjs');
 const cache=path.join(root,'cache');fs.mkdirSync(cache,{mode:0o700});
 const baseCached=prepareCached(source,root,cache);
 const editedCached=prepareCached(one.source,root,cache);
 assert.notEqual(baseCached.cache.key,editedCached.cache.key);
 assert.equal(editedCached.cache.status,'miss');
 assert.equal(prepareCached(one.source,root,cache).cache.status,'hit');
 assert.equal(editedCached.effect,prepare(one.source,root).generated.effect);
 for(const patch of [
  {function:'lib_missing',sourceSha256:g.sourceSha256,expression:'0.5'},
  {function:'lib_height',sourceSha256:g.sourceSha256,expression:'hs_time'},
  {function:'lib_height',sourceSha256:g.sourceSha256,expression:'uv'},
 ])assert.throws(()=>prepare({...source,expressionOverrides:[patch]},root));
 assert.throws(()=>prepare({...source,expressionOverrides:[...one.source.expressionOverrides,...one.source.expressionOverrides]},root),/duplicate/);
 const editedBundle=prepare(one.source,root).generated;
 const mapping=editedBundle.sourceMap.modules.find(m=>m.function==='lib_height');
 assert.equal(mapping.path,'<pipeline>');
 assert.equal(mapping.pointer,'/expressionOverrides/0/expression');
 const {diagnose}=require('../tools/shader-builder/engine/pass_diagnostics.cjs');
 const diag=diagnose(editedBundle,'FAIL: native OBS effect compilation /tmp/test.effect ('+mapping.bodyStart+', 1): invalid',1).diagnostics[0];
 assert.equal(diag.sourceFile,'<pipeline>');assert.equal(diag.pointer,mapping.pointer);
 const g1=graph(one.source);
 assert.equal(g1.nodes.find(n=>n.id==='0.0.1').text,'0.75');
 const two=change(sorted(one.source),g1,{node:'0.1.0',copyFrom:'0.0.0'});
 assert.match(two.expression,/\(uv\.x\)/);
 assert.equal(two.source.expressionOverrides.length,1);
 const value=get('pipeline-evaluate',{source:two.source,function:'lib_height',args:[[.4,.8]]});
 assert.ok(Math.abs(value.value-.4)<1e-6);
 const three=change(two.source,graph(two.source),{node:'0',value:'-'});
 assert.match(three.expression,/-/);
 const bad=(req,re)=>{const r=run('pipeline-expression-edit',req);assert.notEqual(r.status,0);assert.match(r.stderr,re);};
 const req={source,function:'lib_height',revision:g.revision};
 bad({...req,revision:'stale',edit:{node:'0.0.1',value:'0.8'}},/stale/);
 bad({...req,edit:{node:'0.0.1',value:'hs_time'}},/literal/);
 bad({...req,edit:{node:'0.0.1',copyFrom:'0.0.0.0'}},/type/);
 bad({...req,edit:{node:'0.0.0',value:'z'}},/swizzle|type/);
 bad({...req,edit:{node:'0',value:';'}},/operator/);
 bad({...req,edit:{node:'0.0',copyFrom:'0'}},/cycle|ancestor/);
 const reset=change(three.source,graph(three.source),{reset:true});
 assert.equal(reset.source.expressionOverrides,undefined);
 assert.equal(prepare(reset.source,root).generated.effect,prepare(source,root).generated.effect);
 fs.writeFileSync(file,JSON.stringify({...mod,functions:[{...mod.functions[0],expression:'uv.x'},mod.functions[1]]}));
 assert.throws(()=>prepare(one.source,root),/stale/);
 console.log('PASS typed expression graph edits, copy wiring, revision checks, immutable imports, reset and invalid type rejection');
}finally{fs.rmSync(root,{recursive:true,force:true});}
