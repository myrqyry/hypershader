'use strict';
// Explicit, same-size MAIN hook chain subset. Not a GLSL compiler or mpv host.
const {normalize}=require('./pass_authoring.cjs');
const fail=(i,message)=>{throw Error('mpv hook '+(i+1)+': '+message);};
const mask=s=>s.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g,m=>m.replace(/[^\n]/g,' '));
function convert(source){
 if(typeof source!=='string'||!source.trim()||source.length>262144)throw Error('mpv source must be 1–262144 characters');
 // Ignore block comments before scanning metadata; preserve line comments
 // and line boundaries so commented-out directives are not active.
 source=source.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g,m=>m.startsWith('/*')?m.replace(/[^\n]/g,' '):m);
 const stages=[];let stage=null;
 for(const line of source.replace(/\r\n?/g,'\n').split('\n')){
  const directive=/^\s*\/\/!([A-Z]+)(?:\s+(.*?))?\s*$/.exec(line);
  if(directive){
   const [,key,arg='']=directive;
   if(!stage||mask(stage.body).trim()){stage={body:'',binds:[],hook:false,save:null};stages.push(stage);}
   const i=stages.length-1;
   if(key==='DESC')continue;
   if(key==='HOOK'){
    if(arg!=='MAIN'||stage.hook)fail(i,'only one HOOK MAIN is supported');
    stage.hook=true;
   }else if(key==='BIND'){
    if(!/^[A-Z][A-Z0-9_]{0,47}$/.test(arg)||stage.binds.includes(arg))fail(i,'invalid or duplicate BIND');
    stage.binds.push(arg);
   }else if(key==='SAVE'){
    if(stage.save||!/^[A-Z][A-Z0-9_]{0,47}$/.test(arg)||['MAIN','HOOKED','OUTPUT','NATIVE','RGB','LUMA','CHROMA','ALPHA','XYZ','CHROMA_SCALED','ALPHA_SCALED','LINEAR','SIGMOID','PREKERNEL','POSTKERNEL','SCALED','NATIVE_CROPPED'].includes(arg))fail(i,'invalid SAVE name');
    stage.save=arg;
   }else fail(i,'unsupported directive '+key);
  }else if(/^\s*\/\/!/.test(line))throw Error('Malformed mpv directive');
  else if(stage){stage.body+=line+'\n';}
  else if(mask(line).trim())throw Error('Expected mpv hook directives before code');
 }
 if(stages.length<2||stages.length>9)throw Error('Expected two to nine explicit MAIN hooks');
 const saved=new Map(),passes=[];let draw;
 for(const [i,s] of stages.entries()){
  const final=i===stages.length-1;
  if(!s.hook||!s.binds.length)fail(i,'HOOK MAIN and explicit BIND required');
  if(final?s.save!==null:!s.save)fail(i,final?'final hook must not SAVE':'intermediate hook must SAVE');
  if(s.save&&saved.has(s.save))fail(i,'duplicate SAVE');
  const bindings=new Map();
  for(const name of s.binds){
   if(name==='HOOKED')bindings.set(name,'image');
   else if(saved.has(name))bindings.set(name,'hs_pass_'+saved.get(name));
   else fail(i,'unknown BIND '+name);
  }
  const clean=mask(s.body);
  const entry=/^\s*vec4\s+hook\s*\(\s*(?:void\s*)?\)\s*\{/.exec(clean);
  if(!entry)fail(i,'expected one vec4 hook() body');
  let depth=1,end=entry[0].length;
  for(;end<clean.length&&depth;end++){if(clean[end]==='{')depth++;else if(clean[end]==='}')depth--;}
  if(depth||clean.slice(end).trim())fail(i,'unsupported code outside hook body');
  const body=clean.slice(entry[0].length,end-1);
  if(/[#"'\x60]|\/\*|\b(?:uniform|sampler\w*|texture\w*|mat[234]\w*|u?int\d*|ivec[234]|uvec[234]|discard|dFdx|dFdy|fwidth|texelFetch|gl_\w+|layout|precision|struct|mod|atan)\b/.test(body))fail(i,'unsupported GLSL syntax');
  if(/\b(?:hs_\w*|pipeline_\w*|lib_\w*|audio_\w*|image|v|dataSampler|textureSampler|float[234])\b/.test(body))fail(i,'reserved native identifier');
  const used=new Set();
  const aliases={vec2:'float2',vec3:'float3',vec4:'float4',mix:'lerp',fract:'frac'};
  let lowered=body.replace(/\b([A-Z][A-Z0-9_]*?)_(tex|pos|pt|size)\b(\s*\()?/g,(whole,name,kind,paren)=>{
   if(!bindings.has(name))fail(i,'unknown sampler '+name);
   const texture=bindings.get(name);
   if(kind==='tex'){
    if(!paren)fail(i,'expected texture call');
    if(name!=='HOOKED')used.add(saved.get(name));
    return texture+'.Sample(textureSampler,';
   }
   if(paren)fail(i,'invalid coordinate expression');
   if(kind==='pos')return 'v.uv';
   // All supported resources use the same source dimensions.
   return kind==='pt'?'(1.0/hs_resolution.xy)':'(hs_resolution.xy)';
  });
  // Reject any foreign texture helpers not explicitly handled.
  if(/\b[A-Z][A-Z0-9_]*_[A-Za-z][A-Za-z0-9_]*\b/.test(lowered))fail(i,'unsupported texture helper');
  lowered=lowered.replace(/\b(vec[234]|mix|fract)\b/g,x=>aliases[x])
   .replace(/\bfloat([234])\(\s*([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)\s*\)/g,(_,n,v)=>'float'+n+'('+Array(Number(n)).fill(v).join(',')+')');
  const part={reads:[...used].map(pass=>({pass,frame:'current'})),body:lowered.trim()};
  if(final)draw=part;
  else{const id='hook_'+i;passes.push({id,size:{divisor:1},format:'rgba32f',...part});saved.set(s.save,id);}
 }
 const doc={version:1,kind:'pipeline',parameters:[],passes,draw};
 normalize(doc);
 return doc;
}
module.exports={convert};
