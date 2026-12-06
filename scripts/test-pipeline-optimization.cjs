'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
const root=fs.mkdtempSync(path.join(os.tmpdir(),'hs-fold-'));
try{
 const functions=[
  {name:'lib_fold',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x*(2.0*3.0+0.5) + (4.0/2.0)'},
  {name:'lib_edge',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x + (1.0/3.0) + (0.0*sqrt(x)) + (1.0/0.0)'},
  {name:'lib_integer',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x + (1/2)'},
  {name:'lib_swizzle',returns:'float',parameters:[{name:'uv',type:'float2'}],expression:'uv.y*(2.0+3.0)'},
  {name:'lib_negative',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x + (-2.0 * 3.0)'},
  {name:'lib_tiny',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x+(1.0+7.888609052210118e-31)'},
  {name:'lib_zero',returns:'float',parameters:[{name:'x',type:'float'}],expression:'x + (2.0-2.0) + (-0.0)'}
 ];
 fs.writeFileSync(path.join(root,'math.json'),JSON.stringify({version:1,kind:'module',functions}));
 const source={version:1,kind:'pipeline',imports:['math.json'],passes:[{id:'p',size:{divisor:1},format:'rgba16f',reads:[],body:'return float4(lib_fold(v.uv.x),0,0,1);'}],draw:{reads:[{pass:'p',frame:'current'}],body:'return hs_pass_p.Sample(dataSampler,v.uv);'}};
 const baseline=prepare(source,root),opt=prepare({...source,optimization:'exact-constants'},root);
 assert.notEqual(opt.generated.effect,baseline.generated.effect);
 assert.notEqual(opt.generated.buildKey,baseline.generated.buildKey);
 assert.match(opt.generated.effect,/return \(x\*\(6\.5\) \+ \(2\.0\)\);/);
 assert.match(opt.generated.effect,/return \(uv.y\*\(5\.0\)\);/);
 assert.match(opt.generated.effect,/return \(x \+ \(-6\.0\)\);/);
 assert.match(opt.generated.effect,/1\.0\/3\.0/);
 assert.match(opt.generated.effect,/0\.0\*sqrt\(x\)/);
 assert.match(opt.generated.effect,/1\.0\/0\.0/);
 assert.match(opt.generated.effect,/1\/2/);
 assert.match(opt.generated.effect,/2\.0-2\.0/);
 assert.match(opt.generated.effect,/-0\.0/);
 assert.match(opt.generated.effect,/1\.0\+7\.888609052210118e-31/);
 const {inspect}=require('../tools/shader-builder/engine/pass_analysis.cjs');
 assert.deepEqual(inspect(opt.ir,opt.generated,1920,1080,4).optimization,opt.generated.optimization);
 assert.equal(opt.generated.optimization.mode,'exact-constants');
 assert.ok(opt.generated.optimization.folds>=4);
 assert.equal(opt.generated.effect,prepare({...source,optimization:'exact-constants'},root).generated.effect);
 assert.equal(fs.readFileSync(path.join(root,'math.json'),'utf8'),JSON.stringify({version:1,kind:'module',functions}));
 assert.throws(()=>prepare({...source,optimization:'fast-math'},root),/optimization/);
 console.log('PASS opt-in exact constant folding and preservation of unsafe/nonconstant expressions');
}finally{fs.rmSync(root,{recursive:true,force:true});}
