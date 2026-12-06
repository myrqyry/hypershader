'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {spawnSync}=require('node:child_process');
const {analyze,evaluate}=require('../tools/shader-builder/engine/pass_analysis.cjs');
const root=fs.mkdtempSync(path.join(os.tmpdir(),'hs-gradient-'));
try {
 const f=(name,returns,parameters,expression)=>({name,returns,parameters:parameters.map(([name,type])=>({name,type})),expression});
 const functions=[
 f('lib_square','float',[['x','float']],'x*x'),
 f('lib_height','float',[['uv','float2']],'lib_square(uv.x)+sin(uv.y)*0.5'),
 f('lib_vector','float3',[['uv','float2']],'float3(uv.x*uv.y,uv.y*uv.y,exp(uv.x))'),
 f('lib_normal','float3',[['p','float3']],'normalize(p)'),
 f('lib_dot','float',[['p','float3']],'dot(p,p)'),
 f('lib_clamp','float',[['x','float']],'saturate(x)'),
 f('lib_invalid','float',[['x','float']],'sqrt(x)'),
 f('lib_discrete','float',[['x','float']],'floor(x)'),
 f('lib_power','float',[['x','float'],['y','float']],'pow(x,y)'),
 f('lib_mix','float',[['x','float']],'smoothstep(0.0,1.0,x)'),
 f('lib_div','float',[['x','float']],'1.0/x'),
 f('lib_branch','float',[['x','float']],'x>0.0?x:-x')];
 fs.writeFileSync(path.join(root,'math.json'),JSON.stringify({version:1,kind:'module',functions}));
 const source={version:1,kind:'pipeline',imports:['math.json'],passes:[{id:'p',size:{divisor:1},format:'rgba16f',reads:[],body:'return float4(lib_height(v.uv),0.0,0.0,1.0);'}],draw:{reads:[{pass:'p',frame:'current'}],body:'return hs_pass_p.Sample(dataSampler,v.uv);'}};
 const cli=path.join(__dirname,'../tools/shader-builder/native_cli.cjs');
 function call(fn,args,parameter){return spawnSync(process.execPath,[cli,'pipeline-differentiate','--root',root],{input:JSON.stringify({source,function:fn,args,parameter}),encoding:'utf8'});}
 function good(fn,args,p){const r=call(fn,args,p);assert.equal(r.status,0,r.stderr);return JSON.parse(r.stdout);}
 function bad(fn,args,p,re){const r=call(fn,args,p);assert.notEqual(r.status,0);assert.match(r.stderr,re);}
 const near=(a,b,tol=1e-9)=>assert.ok(Math.abs(a-b)<tol,a+' != '+b);
 let r=good('lib_height',[[0.4,0.6]],'uv');
 assert.deepEqual(r.inputComponents,['x','y']);assert.deepEqual(r.outputComponents,['value']);
 near(r.value,0.16+Math.sin(0.6)*0.5);near(r.jacobian[0][0],0.8);near(r.jacobian[0][1],0.5*Math.cos(0.6));
 r=good('lib_vector',[[0.4,0.6]],'uv');assert.deepEqual(r.outputComponents,['x','y','z']);
 near(r.jacobian[0][0],0.6);near(r.jacobian[0][1],0.4);near(r.jacobian[1][0],0);near(r.jacobian[1][1],1.2);near(r.jacobian[2][0],Math.exp(.4));
 r=good('lib_normal',[[3,4,0]],'p');near(r.jacobian[0][0],.128);near(r.jacobian[0][1],-.096);near(r.jacobian[2][2],.2);
 assert.deepEqual(good('lib_dot',[[1,2,3]],'p').jacobian,[[2,4,6]]);
 near(good('lib_power',[2,3],'x').jacobian[0][0],12);near(good('lib_power',[2,3],'y').jacobian[0][0],8*Math.log(2));
 near(good('lib_mix',[.4],'x').jacobian[0][0],1.44);
 near(good('lib_clamp',[2],'x').jacobian[0][0],0);
 bad('lib_clamp',[1],'x',/nondifferentiable/);bad('lib_invalid',[-1],'x',/domain/);
 bad('lib_normal',[[0,0,0]],'p',/domain/);bad('lib_div',[0],'x',/domain/);
 bad('lib_discrete',[1.3],'x',/unsupported/);bad('lib_branch',[1.3],'x',/unsupported/);
 bad('lib_height',[[.1,.2]],'bad',/parameter/);bad('lib_height',[[.1]],'uv',/argument/);
 const a=analyze([{path:'math.json',functions}]).functions;
 for(const uv of [[.1,.2],[.3,.7],[.8,.5]]) {
  const j=good('lib_vector',[uv],'uv').jacobian;
  for(let c=0;c<2;c++){
   const plus=uv.slice(),minus=uv.slice(),eps=.001;plus[c]+=eps;minus[c]-=eps;
   const p=evaluate(a,'lib_vector',[plus]).value,m=evaluate(a,'lib_vector',[minus]).value;
   for(let row=0;row<3;row++)near(j[row][c],(p[row]-m[row])/(2*eps),.0002);
  }
 }
 console.log('PASS forward Jacobians, vector chain rule, native evaluator finite differences and conservative domain rejection');
} finally {fs.rmSync(root,{recursive:true,force:true});}
