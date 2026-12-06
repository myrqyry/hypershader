'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {spawnSync}=require('node:child_process');
const cli=path.join(__dirname,'../tools/shader-builder/native_cli.cjs');
const work=fs.mkdtempSync(path.join(os.tmpdir(),'hs-cache-test-'));
try{
 const root=path.join(work,'source'),cache=path.join(work,'cache');
 fs.mkdirSync(root);fs.mkdirSync(cache,{mode:0o700});
 const mod=(expression)=>JSON.stringify({version:1,kind:'module',functions:[{name:'lib_height',returns:'float',parameters:[{name:'x',type:'float'}],expression}]});
 fs.writeFileSync(path.join(root,'math.json'),mod('x*(2.0+3.0)'));
 const source={version:1,kind:'pipeline',imports:['math.json'],optimization:'exact-constants',passes:[{id:'p',size:{divisor:1},format:'rgba16f',reads:[],body:'return float4(lib_height(v.uv.x),0,0,1);'}],draw:{reads:[{pass:'p',frame:'current'}],body:'return hs_pass_p.Sample(dataSampler,v.uv);'}};
 const run=(doc=source,dir=root,opts=['--cache',cache],op='pipeline-bundle')=>spawnSync(process.execPath,[cli,op,'--root',dir,...opts],{input:JSON.stringify(doc),encoding:'utf8'});
 const get=(...args)=>{const r=run(...args);assert.equal(r.status,0,r.stderr);return JSON.parse(r.stdout);};
 const plain=get(source,root,[]);
 const cold=get();assert.equal(cold.cache.status,'miss');assert.equal(cold.effect,plain.effect);
 const warm=get();assert.equal(warm.cache.status,'hit');assert.equal(warm.cache.key,cold.cache.key);
 assert.deepEqual(warm.sourceMap,plain.sourceMap);assert.deepEqual(warm.optimization,plain.optimization);
 assert.equal(run(source,root,['--cache',cache],'pipeline-compile').stdout,plain.effect);
 const copied=path.join(work,'copy');fs.cpSync(root,copied,{recursive:true});
 assert.equal(get(source,copied).cache.status,'hit');
 fs.writeFileSync(path.join(root,'unreferenced.json'),mod('x'));
 assert.equal(get().cache.status,'hit');
 fs.writeFileSync(path.join(root,'math.json'),mod('x*(2.0+4.0)'));
 const changed=get();assert.equal(changed.cache.status,'miss');assert.notEqual(changed.cache.key,cold.cache.key);
 assert.notEqual(changed.effect,cold.effect);
 const dir=path.join(cache,'hypershader-pipeline-v1'),entry=path.join(dir,changed.cache.key+'.json');
 fs.writeFileSync(entry,'broken');
 assert.equal(get().cache.status,'miss');assert.equal(get().cache.status,'hit');
 const altered=JSON.parse(fs.readFileSync(entry));altered.bundle.effect+='// accidental modification';
 fs.writeFileSync(entry,JSON.stringify(altered));
 assert.equal(get().effect,changed.effect);assert.equal(get().cache.status,'hit');
 fs.unlinkSync(entry);fs.symlinkSync(path.join(root,'math.json'),entry);
 assert.equal(get().cache.status,'bypass');
 assert.equal(fs.readlinkSync(entry),path.join(root,'math.json'));
 assert.equal(fs.readFileSync(path.join(root,'math.json'),'utf8'),mod('x*(2.0+4.0)'));
 const bad=structuredClone(source);bad.passes[0].body='return hs_pass_p.Sample(dataSampler,v.uv);';
 assert.notEqual(run(bad).status,0);
 assert.notEqual(run(source,root,['--cache',cache],'pipeline-inspect').status,0);
 fs.unlinkSync(path.join(root,'math.json'));assert.notEqual(run().status,0);
 // Compiler source changes must invalidate even byte-identical output.
 const copiedCompiler=path.join(work,'compiler');
 fs.mkdirSync(copiedCompiler);
 fs.copyFileSync(cli,path.join(copiedCompiler,'native_cli.cjs'));
 fs.cpSync(path.join(path.dirname(cli),'engine'),path.join(copiedCompiler,'engine'),{recursive:true});
 const copiedRun=()=>spawnSync(process.execPath,[path.join(copiedCompiler,'native_cli.cjs'),'pipeline-bundle','--root',copied,'--cache',cache],{input:JSON.stringify(source),encoding:'utf8'});
 const firstCopy=copiedRun();assert.equal(firstCopy.status,0,firstCopy.stderr);
 assert.equal(JSON.parse(firstCopy.stdout).cache.status,'hit');
 fs.appendFileSync(path.join(copiedCompiler,'engine','pass_optimization.cjs'),'\n// compiler change\n');
 const secondCopy=copiedRun();assert.equal(secondCopy.status,0,secondCopy.stderr);
 assert.equal(JSON.parse(secondCopy.stdout).cache.status,'miss');
 assert.equal(JSON.parse(secondCopy.stdout).effect,plain.effect);
 // Bound cache entries without touching unrelated files.
 fs.writeFileSync(path.join(dir,'keep.txt'),'not a cache entry');
 for(let i=0;i<34;i++){
   const variant=structuredClone(source);
   variant.passes[0].body=source.passes[0].body+' // variant '+i;
   assert.equal(get(variant,copied).cache.status,'miss');
 }
 assert.ok(fs.readdirSync(dir).filter(n=>/^[a-f0-9]{64}\.json$/.test(n)&&fs.lstatSync(path.join(dir,n)).isFile()).length<=32);
 assert.equal(fs.readFileSync(path.join(dir,'keep.txt'),'utf8'),'not a cache entry');
 console.log('PASS persistent generated-artifact cache, exact payload parity, dependency invalidation, corruption recovery, symlink bypass and missing-input rejection');
}finally{fs.rmSync(work,{recursive:true,force:true});}
