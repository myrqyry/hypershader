'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {spawnSync}=require('node:child_process');
const cli=path.join(__dirname,'../tools/shader-builder/native_cli.cjs'),root=fs.mkdtempSync(path.join(os.tmpdir(),'hs-analysis-'));
try{
 const f=(name,returns,parameters,expression)=>({name,returns,parameters:parameters.map(([name,type])=>({name,type})),expression});
 const functions=[
 f('lib_square','float',[['x','float']],'x*x'),
 f('lib_color','float3',[['rgb','float3'],['gain','float']],'saturate(rgb*gain)'),
 f('lib_risk','float',[['x','float']],'sqrt(x) + 1.0 / x'),
 f('lib_guard','float',[['x','float']],'x > 0.0 ? sqrt(x) : 0.0'),
 f('lib_luma','float',[['rgb','float3']],'dot(rgb,float3(0.2126,0.7152,0.0722))'),
 f('lib_combo','float',[['x','float']],'lib_square(x)+2.0*3.0')];
 const save=()=>fs.writeFileSync(path.join(root,'math.json'),JSON.stringify({version:1,kind:'module',functions}));save();
 const source={version:1,kind:'pipeline',imports:['math.json'],passes:[{id:'cache',size:{width:37,height:160},format:'rgba32f',bake:true,reads:[],body:'return float4(lib_square(v.uv.x),0,0,1);'},{id:'trail',size:{divisor:2},format:'rgba16f',reads:[{pass:'cache',frame:'current'},{pass:'trail',frame:'previous'}],body:'return hs_pass_cache.Sample(dataSampler,v.uv)+hs_pass_trail_previous.Sample(dataSampler,v.uv);'}],draw:{reads:[{pass:'trail',frame:'current'}],body:'return hs_pass_trail.Sample(dataSampler,v.uv);'}};
 const run=(op,input)=>spawnSync(process.execPath,[cli,op,'--root',root],{input:JSON.stringify(input),encoding:'utf8'});
 const get=(op,input)=>{const r=run(op,input);assert.equal(r.status,0,r.stderr);return JSON.parse(r.stdout);};
 const report=get('pipeline-inspect',{source,width:1920,height:1080,sourceBytesPerPixel:4});
 assert.equal(report.graph.nodes.length,3);
 assert.deepEqual(report.graph.edges.map(e=>[e.from,e.to,e.frame]),[['cache','trail','current'],['trail','trail','previous'],['trail','draw','current']]);
 assert.equal(report.resources[0].historyBytes,37*160*16*2);
 assert.equal(report.resources[1].historyBytes,960*540*8*2);
 assert.equal(report.logicalBytes,report.historyBytes+1920*1080*4*3+4);
 assert.equal(report.budgetBytes,512*1024*1024);
 assert.equal(report.withinBudget,true);
 const huge=get('pipeline-inspect',{source,width:16384,height:16384,sourceBytesPerPixel:8});
 assert.equal(huge.withinBudget,false);
 assert.notEqual(run('pipeline-inspect',{source,width:1920,height:1080,sourceBytesPerPixel:16}).status,0);
 const variant=get('pipeline-variant',{source,overrides:{trail:{size:{divisor:4}}}});
 assert.deepEqual(variant.passes[1].size,{divisor:4});
 assert.deepEqual(variant.passes[0],source.passes[0]);
 assert.deepEqual(variant.imports,source.imports);
 assert.notEqual(run('pipeline-variant',{source,overrides:{cache:{size:{divisor:4}}}}).status,0);
 assert.notEqual(run('pipeline-variant',{source,overrides:{trail:{format:'rgba32f'}}}).status,0);
 assert.equal(report.functions.find(x=>x.name==='lib_color').returnType,'float3');
 assert.ok(report.warnings.some(x=>x.function==='lib_risk'&&x.operation==='/'));
 assert.ok(report.warnings.some(x=>x.function==='lib_risk'&&x.operation==='sqrt'));
 const evalFn=(name,args)=>get('pipeline-evaluate',{source,function:name,args});
 assert.equal(evalFn('lib_combo',[2]).value,10);
 assert.deepEqual(evalFn('lib_color',[[0.25,0.5,0.75],2]).value,[0.5,1,1]);
 assert.equal(evalFn('lib_guard',[-1]).value,0);
 const bad=evalFn('lib_risk',[-1]);assert.equal(bad.finite,false);assert.ok(bad.events.some(x=>x.operation==='sqrt'));assert.equal(bad.value,null);
 assert.ok(Math.abs(evalFn('lib_luma',[[1,1,1]]).value-1)<1e-6);
 assert.ok(evalFn('lib_combo',[2]).trace.some(x=>x.function==='lib_square'));
 assert.notEqual(run('pipeline-evaluate',{source,function:'lib_color',args:[1,2]}).status,0);
 functions.push(f('lib_bad','float3',[['x','float']],'x.zy'));save();
 assert.notEqual(run('pipeline-inspect',{source,width:100,height:100,sourceBytesPerPixel:4}).status,0);
 console.log('PASS typed expression inspection, resource reflection, CPU trace, numerical diagnostics and invalid type rejection');
}finally{fs.rmSync(root,{recursive:true,force:true});}
