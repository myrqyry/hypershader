/* Original, local Twigl dialect adapter. External format boundary; no upstream application runtime is bundled. Browser snippet code is
 * separately attributed. Native export is a candidate, not a GLSL compiler. */
(function(root,factory){const api=factory(typeof module==="object"?require("./twigl-snippets.js"):root.HSTwiglSnippets);if(typeof module==='object')module.exports=api;else root.HSTwigl=api;})(globalThis,function(browserSnippets){
'use strict';
const modes=['classic','geek','geeker','geekest'];
const maxSource=65536;
const tokens=/\/\*[\s\S]*?\*\/|\/\/[^\n]*|[A-Za-z_]\w*|[0-9]+(?:\.[0-9]*)?(?:[eE][+-]?[0-9]+)?|\.[0-9]+(?:[eE][+-]?[0-9]+)?|[^\s]|\s+/g;
const comment=x=>x.startsWith('//')||x.startsWith('/*');
const maskComments=s=>s.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g,x=>x.replace(/[^\n]/g,' '));
const nativeSnippets=String.raw`float3 hsv(float h,float s,float v){
  float3 p=abs(frac(float3(h,h,h)+float3(0.0,2.0/3.0,1.0/3.0))*6.0-3.0);
  return v*lerp(float3(1,1,1),clamp(p-1.0,0.0,1.0),s);
}
const float PI=3.141592653589793;
const float PI2=6.283185307179586;
float fsnoise(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float fsnoiseDigits(float2 p){return frac(sin(dot(p,float2(0.129898,0.78233)))*437.585453);}
`;
const nativeMath=String.raw`float hs_twigl_atan(float v){return atan2(v,1.0);}
float hs_twigl_mod(float x,float y){return x-y*floor(x/y);}
`;
function check(source,mode){
 if(!modes.includes(mode))throw Error('Unknown Twigl mode');
 if(typeof source!=='string'||!source.trim()||source.length>maxSource)throw Error('Source must be 1–65536 characters');
}
function prepare(source,mode){
 check(source,mode);
 const classic=mode==='classic', implicit=mode==='geeker'||mode==='geekest';
 const names=classic?['resolution','mouse','time','frame','sound','backbuffer']:['r','m','t','f','s','b'];
 const types=['vec2','vec2','float','float','float','sampler2D'];
 const aliases=Object.fromEntries(names.map((n,i)=>[n,types[i]]));
 let clean=maskComments(source);
 if(/\b(?:outColor[0-9]+|backbuffer[0-9]+|o[0-9]+|b[0-9]+|gl_FragData)\b|\blayout\s*\(/.test(clean))throw Error('Multiple render targets are not supported by this single-output adapter');
 // Remove only verified header declarations, retaining line numbers.
 const strip=(re,accept)=>{const edits=[];for(const m of clean.matchAll(re)){accept(m);edits.push([m.index,m[0].length]);}
 for(const [i,n] of edits.reverse()){source=source.slice(0,i)+source.slice(i,i+n).replace(/[^\n]/g,' ')+source.slice(i+n);}
 clean=maskComments(source);};
 strip(/^\s*#version\s+(?:100|300\s+es)\s*$/gm,()=>{});
 if(/^\s*#/m.test(clean))throw Error('Preprocessor directive is not supported (except #version)');
 strip(/\bprecision\s+(?:lowp|mediump|highp)\s+(?:float|int)\s*;/g,()=>{});
 const declared=new Set();
 strip(/\buniform\s+(?:(?:lowp|mediump|highp)\s+)?(\w+)\s+(\w+)\s*;/g,m=>{
  if(aliases[m[2]]!==m[1])throw Error('Unsupported uniform: '+m[2]);
  if(declared.has(m[2]))throw Error('Duplicate uniform: '+m[2]);
  declared.add(m[2]);
 });
 const output=classic?'outColor':'o';
 strip(/\bout\s+vec4\s+(\w+)\s*;/g,m=>{if(m[1]!==output)throw Error('Unsupported fragment output: '+m[1]);});
 if(/\buniform\b|\b(?:varying|attribute|inout)\b/.test(clean))throw Error('Unsupported uniform or interface declaration');
 const hasMain=/\bvoid\s+main\s*\(\s*(?:void\s*)?\)\s*\{/.test(clean);
 if(!hasMain&&mode!=='geekest')throw Error('Expected void main()');
 if(!hasMain){source='void main(){\n'+source+'\n}';clean=maskComments(source);}
 // Runtime aliases are code identifiers, never struct fields or vector swizzles.
 const walk=(s,visit)=>{
  let prev='';
  return s.match(tokens).map(x=>{
   if(comment(x)||!x.trim())return x;
   const result=prev==='.'?x:visit(x);
   prev=x;return result;
  }).join('');
 };
 const identifierUses=s=>{
  const used=new Set();walk(s,x=>{if(/^[A-Za-z_]\w*$/.test(x))used.add(x);return x;});return used;
 };
 const used=identifierUses(source);
 if(!implicit)for(const n of names)if(used.has(n)&&!declared.has(n))throw Error('Declare uniform '+n+' or use an automatic mode');
 const replace=(s,map)=>walk(s,x=>Object.hasOwn(map,x)?map[x]:x);
 const headerNames=implicit?names:names.filter(n=>declared.has(n));
 const browserHeader=headerNames.map(n=>'uniform '+aliases[n]+' '+n+';').join('\n');
 if(mode==='geekest'&&typeof browserSnippets!=='string')throw Error('Geekest snippet library missing');
 const browser='#version 300 es\nprecision highp float;\nprecision highp int;\n'+browserHeader+'\nout vec4 hs_twigl_output;\n'+(mode==='geekest'?browserSnippets:'')+'\n'+replace(source,{gl_FragColor:'hs_twigl_output',[output]:'hs_twigl_output',FC:'gl_FragCoord',texture2D:'texture'});
 let native=null,nativeError='';
 try{
  if(/\b(?:mat[234]|rotate2D|rotate3D|snoise[234]D|discard|dFdx|dFdy|fwidth|texelFetch|textureLod|textureSize|uint|uvec[234]|sampler2D|gl_FragDepth)\b/.test(clean))throw Error('Native export: matrix, derivative, advanced texture or unsupported GLSL feature; browser preview remains available');
  if(/\bhs_twigl_\w*/.test(clean))throw Error('Reserved adapter identifier');
  // Avoid altering local variables that shadow foreign runtime uniforms.
  for(const n of headerNames)if(new RegExp('\\b(?:float|int|vec[234]|bool)\\s+'+n+'\\b').test(clean))throw Error('Native export cannot safely resolve shadowed uniform '+n);
  const needsHistory=used.has(names[5])&&headerNames.includes(names[5]);
  const needsSound=used.has(names[4])&&headerNames.includes(names[4]);
  const needsPointer=used.has(names[1])&&headerNames.includes(names[1]);
  let body=source;
  // Only the explicit Twigl backbuffer texture is supported. Flip its
  // normalized y coordinate at the native/browser coordinate boundary.
  body=body.replace(new RegExp('\\b(?:texture2D|texture)\\s*\\(\\s*'+names[5]+'\\s*,','g'),'hs_twigl_history(');
  if(/\b(?:texture2D|texture)\s*\(/.test(maskComments(body)))throw Error('Native export supports only sampling the Twigl backbuffer');
  // libobs effect functions do not reliably overload by argument count.
  // Identify the arity of nested atan calls without touching comments.
  const parts=body.match(tokens);
  for(let i=0;i<parts.length;i++){
   if(parts[i]!=='atan')continue;
   let j=i+1;while(j<parts.length&&(!parts[j].trim()||comment(parts[j])))j++;
   if(parts[j]!=='(')continue;
   let depth=0,commas=0;
   for(;j<parts.length;j++){
    if(parts[j]==='(')depth++;
    if(parts[j]===')'&&--depth===0)break;
    if(parts[j]===','&&depth===1)commas++;
   }
   if(commas===1)parts[i]='atan2';
  }
  body=parts.join('');
  const map={vec2:'float2',vec3:'float3',vec4:'float4',ivec2:'int2',ivec3:'int3',ivec4:'int4',fract:'frac',mix:'lerp',atan:'hs_twigl_atan',mod:'hs_twigl_mod',gl_FragColor:'hs_twigl_color',[output]:'hs_twigl_color',gl_FragCoord:'hs_twigl_coord',FC:'hs_twigl_coord'};
  const mapped=['(hs_resolution.xy)','(float2(hs_pointer.x/hs_resolution.x*2.0-1.0,1.0-hs_pointer.y/hs_resolution.y*2.0))','hs_time','(float(hs_frame_index))','audio_level'];
  headerNames.forEach(n=>{const i=names.indexOf(n);if(i<5)map[n]=mapped[i];});
  body=replace(body,map);
  if(needsHistory&&identifierUses(body).has(names[5]))throw Error('Native export supports only direct backbuffer texture calls');
  const main=/\bvoid\s+main\s*\(\s*(?:void\s*)?\)/.exec(maskComments(body));
  if(!main)throw Error('Native export could not resolve the entry point');
  body=body.slice(0,main.index)+'void hs_twigl_main(out float4 hs_twigl_color, float4 hs_twigl_coord)'+body.slice(main.index+main[0].length);
  // OBS requires explicit vector splats in some constructors; handle scalar
  // constants/identifiers, leaving general constructors for native validation.
  body=body.replace(/\bfloat([234])\(\s*([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)\s*\)/g,(_,n,v)=>'float'+n+'('+Array(Number(n)).fill(v).join(',')+')');
  native='// @label "Imported Twigl shader"\n// External dialect; validate before applying. Original source license remains applicable.\n'+
  'uniform float4x4 ViewProj;\nuniform float3 hs_resolution;\nuniform float hs_time;\nuniform int hs_frame_index;\n'+
  (needsPointer?'uniform float4 hs_pointer;\n':'')+(needsSound?'uniform float audio_level; // OBS audio input approximation, not Twigl generated sound.\n':'')+
  (needsHistory?'uniform texture2d hs_history;\nsampler_state hsTwiglSampler { Filter=Linear; AddressU=Clamp; AddressV=Clamp; };\nfloat4 hs_twigl_history(float2 uv){return hs_history.Sample(hsTwiglSampler,float2(uv.x,1.0-uv.y));}\n':'')+
  'struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};\nVertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}\n'+
  nativeMath+(mode==='geekest'?nativeSnippets:'')+'\n'+body+
  '\nfloat4 PSMain(VertData v):TARGET {float4 c=float4(0,0,0,0);hs_twigl_main(c,float4(v.uv.x*hs_resolution.x,(1.0-v.uv.y)*hs_resolution.y,0,1));return c;}\ntechnique Draw {pass {vertex_shader=VSDefault(v);pixel_shader=PSMain(v);}}\n';
 }catch(e){nativeError=e.message;}
 return {browser,native,nativeError,mode};
}
function encodeShare(source,mode,soundSource){check(source,mode);const data={source,mode};if(soundSource!==undefined){if(typeof soundSource!=='string'||soundSource.length>maxSource)throw Error('Invalid sound source');data.soundSource=soundSource;}return '#twigl='+encodeURIComponent(JSON.stringify(data));}
function decodeShare(hash){try{
 if(typeof hash!=='string'||!hash.startsWith('#twigl=')||hash.length>maxSource*24)throw Error();
 const data=JSON.parse(decodeURIComponent(hash.slice(7)));check(data.source,data.mode);const result={source:data.source,mode:data.mode};if(data.soundSource!==undefined){if(typeof data.soundSource!=='string'||data.soundSource.length>maxSource)throw Error();result.soundSource=data.soundSource;}return result;
 }catch(e){throw Error('Invalid local Twigl share link');}}
// Legacy Twigl links carry code directly in the query string. Decode locally;
// do not follow redirects, connect to Firebase, or download shader code.
function decodeTwiglUrl(value){
 let url;
 try{url=new URL(value);}catch(e){throw Error('Expected a full https://twigl.app/ link');}
 if(url.origin!=='https://twigl.app'||url.username||url.password)throw Error('Only https://twigl.app/ source links are supported');
 if(url.searchParams.has('ss')||url.searchParams.has('ch'))throw Error('Remote snapshot/broadcast links require opening Twigl and copying its source');
 const raw=url.searchParams.get('mode')??'0';
 if(!/^(?:[0-9]|1[01])$/.test(raw))throw Error('Unknown Twigl mode number');
 const n=Number(raw);if(n>=8)throw Error('Multiple render targets are not supported');
 const mode=modes[n%4],source=url.searchParams.get('source');
 check(source,mode);
 const soundSource=url.searchParams.get('sound')==='true'?url.searchParams.get('soundsource')||'':'';
 if(soundSource.length>maxSource)throw Error('Sound source too large');
 return {source,mode,soundSource};
}
// Only a user-requested public snapshot ID is retrieved. No account, Firebase
// client, analytics, view count mutation, credentials or arbitrary fetch URL.
async function loadTwiglUrl(value,fetcher=globalThis.fetch){
 let url;
 try{url=new URL(value);}catch(e){throw Error('Expected a full https://twigl.app/ link');}
 if(url.origin!=='https://twigl.app'||url.username||url.password)throw Error('Only https://twigl.app/ links are supported');
 if(url.searchParams.has('ch'))throw Error('Live broadcast links are not supported');
 if(!url.searchParams.has('ss'))return decodeTwiglUrl(value);
 const id=url.searchParams.get('ss');
 if(!/^[-_A-Za-z0-9]{20}$/.test(id))throw Error('Invalid public snapshot ID');
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),10000);
 try{
  const response=await fetcher('https://twigl-f67a0.firebaseio.com/snapshot/'+id+'.json',{
   method:'GET',credentials:'omit',redirect:'error',referrerPolicy:'no-referrer',signal:controller.signal
  });
  if(!response.ok)throw Error('Twigl public snapshot returned HTTP '+response.status);
  if(!response.body)throw Error('Empty public snapshot response');
  const reader=response.body.getReader(),decoder=new TextDecoder();let bytes=0,content='';
  try{
   for(;;){
    const part=await reader.read();if(part.done)break;
    bytes+=part.value.byteLength;if(bytes>524288){await reader.cancel();throw Error('Public snapshot is too large');}
    content+=decoder.decode(part.value,{stream:true});
   }
   content+=decoder.decode();
  }finally{reader.releaseLock();}
  const data=JSON.parse(content),graphics=data?.graphics;
  if(!graphics||!Number.isInteger(graphics.mode)||graphics.mode<0||graphics.mode>11)throw Error('Invalid or missing public snapshot');
  if(graphics.mode>=8)throw Error('Multiple render targets are not supported');
  const mode=modes[graphics.mode%4],source=graphics.source;
  check(source,mode);
  const soundSource=data.sound?.source??'';
  if(typeof soundSource!=='string'||soundSource.length>maxSource)throw Error('Invalid or oversized snapshot sound source');
  return {source,mode,soundSource};
 }finally{clearTimeout(timer);}
}
return {modes,prepare,encodeShare,decodeShare,decodeTwiglUrl,loadTwiglUrl};
});
