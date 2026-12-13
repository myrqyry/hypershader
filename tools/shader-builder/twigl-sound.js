/* Local, bounded GPU synthesis for the external vec2 mainSound(float time)
 * contract. The rendered PCM is ordinary stereo audio, not OBS DSP. */
(function(root,factory){const api=factory();if(typeof module==='object')module.exports=api;else root.HSTwiglSound=api;})(globalThis,function(){
'use strict';
const W=256,H=64,blockSize=W*H,maxSeconds=10;
function prepareSound(source){
 if(typeof source!=='string'||!source.trim()||source.length>65536)throw Error('Sound source must be 1–65536 characters');
 const mask=s=>s.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g,x=>x.replace(/[^\n]/g,' '));
 const strip=re=>{const matches=[...mask(source).matchAll(re)];for(const m of matches.reverse())source=source.slice(0,m.index)+source.slice(m.index,m.index+m[0].length).replace(/[^\n]/g,' ')+source.slice(m.index+m[0].length);};
 strip(/^\s*#version\s+(?:100|300\s+es)\s*$/gm);strip(/\bprecision\s+(?:lowp|mediump|highp)\s+(?:float|int)\s*;/g);
 const clean=mask(source);
 if(/^\s*#/m.test(clean)||/\b(?:uniform|layout|sampler2D|samplerCube|gl_FragDepth|hs_sound_\w*)\b/.test(clean))throw Error('Unsupported sound shader directive or interface');
 if(!/\bvec2\s+mainSound\s*\(\s*float\s+\w+\s*\)/.test(clean))throw Error('Expected vec2 mainSound(float time)');
 return '#version 300 es\nprecision highp float;\nprecision highp int;\nuniform float hs_sound_offset;\nuniform float hs_sound_rate;\nout vec4 hs_sound_output;\n'+source+
 '\nvoid main(){float sampleIndex=floor(gl_FragCoord.x)+floor(gl_FragCoord.y)*256.0;vec2 value=clamp(mainSound((hs_sound_offset+sampleIndex)/hs_sound_rate),-1.0,1.0);'+
 'vec2 packed=floor((value*0.5+0.5)*65535.0+0.5);vec2 high=floor(packed/256.0);vec2 low=packed-high*256.0;hs_sound_output=vec4(low.x,high.x,low.y,high.y)/255.0;}\n';
}
class SoundRenderer {
 constructor(source,canvas){
  this.canvas=canvas||document.createElement('canvas');this.canvas.width=W;this.canvas.height=H;
  const gl=this.gl=this.canvas.getContext('webgl2',{alpha:true,premultipliedAlpha:false,preserveDrawingBuffer:true,antialias:false});
  if(!gl)throw Error('WebGL2 sound synthesis unavailable');
  const build=(type,code)=>{const shader=gl.createShader(type);gl.shaderSource(shader,code);gl.compileShader(shader);
   if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS)){const error=gl.getShaderInfoLog(shader);gl.deleteShader(shader);throw Error(error||'Sound shader compile failed');}return shader;};
  let v,f,p;
  try{
   v=build(gl.VERTEX_SHADER,'#version 300 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.0-1.0,0.0,1.0);}');
   f=build(gl.FRAGMENT_SHADER,prepareSound(source));p=gl.createProgram();gl.attachShader(p,v);gl.attachShader(p,f);gl.linkProgram(p);
   if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(p)||'Sound link failed');
   this.program=p;p=null;this.vao=gl.createVertexArray();gl.bindVertexArray(this.vao);
   this.offset=gl.getUniformLocation(this.program,'hs_sound_offset');this.rate=gl.getUniformLocation(this.program,'hs_sound_rate');
   gl.disable(gl.DITHER);this.bytes=new Uint8Array(blockSize*4);
  }finally{if(v)gl.deleteShader(v);if(f)gl.deleteShader(f);if(p)gl.deleteProgram(p);}
 }
 block(offset,rate,count=blockSize){
  if(!this.program||this.gl.isContextLost())throw Error('Sound renderer unavailable');
  if(!Number.isInteger(offset)||offset<0||!Number.isFinite(rate)||rate<8000||rate>96000||!Number.isInteger(count)||count<1||count>blockSize)throw Error('Invalid sound block');
  const gl=this.gl;gl.useProgram(this.program);gl.bindVertexArray(this.vao);gl.viewport(0,0,W,H);gl.uniform1f(this.offset,offset);gl.uniform1f(this.rate,rate);
  gl.drawArrays(gl.TRIANGLES,0,3);gl.readPixels(0,0,W,H,gl.RGBA,gl.UNSIGNED_BYTE,this.bytes);
  if(gl.getError()!==gl.NO_ERROR)throw Error('GPU sound readback failed');
  const left=new Float32Array(count),right=new Float32Array(count);
  for(let i=0;i<count;i++){const j=i*4;left[i]=(this.bytes[j]+256*this.bytes[j+1])/65535*2-1;right[i]=(this.bytes[j+2]+256*this.bytes[j+3])/65535*2-1;}
  return {left,right};
 }
 async render(seconds,rate=48000,{signal,onProgress}={}){
  if(!Number.isFinite(seconds)||seconds<0.1||seconds>maxSeconds||!Number.isInteger(rate)||rate<8000||rate>96000)throw Error('Sound duration or sample rate outside supported range');
  const length=Math.round(seconds*rate),left=new Float32Array(length),right=new Float32Array(length);
  for(let offset=0;offset<length;offset+=blockSize){
   if(signal?.aborted)throw Error('Sound generation cancelled');
   const block=this.block(offset,rate,Math.min(blockSize,length-offset));left.set(block.left,offset);right.set(block.right,offset);
   onProgress?.(Math.min(1,(offset+block.left.length)/length));
   await new Promise(resolve=>setTimeout(resolve,0));
  }
  if(signal?.aborted)throw Error('Sound generation cancelled');
  return {left,right,rate};
 }
 dispose(){const gl=this.gl;if(this.program)gl.deleteProgram(this.program);if(this.vao)gl.deleteVertexArray(this.vao);this.program=null;}
}
function wav({left,right,rate}){
 if(!(left instanceof Float32Array)||!(right instanceof Float32Array)||left.length!==right.length||!Number.isInteger(rate)||rate<8000||rate>96000||left.length>rate*maxSeconds)throw Error('Invalid stereo PCM');
 const out=new ArrayBuffer(44+left.length*4),v=new DataView(out);
 const tag=(offset,s)=>{for(let i=0;i<s.length;i++)v.setUint8(offset+i,s.charCodeAt(i));};
 tag(0,'RIFF');v.setUint32(4,out.byteLength-8,true);tag(8,'WAVE');tag(12,'fmt ');v.setUint32(16,16,true);v.setUint16(20,1,true);v.setUint16(22,2,true);v.setUint32(24,rate,true);v.setUint32(28,rate*4,true);v.setUint16(32,4,true);v.setUint16(34,16,true);tag(36,'data');v.setUint32(40,left.length*4,true);
 const pcm=x=>{x=Number.isFinite(x)?Math.max(-1,Math.min(1,x)):0;return Math.round(x*(x<0?32768:32767));};
 for(let i=0;i<left.length;i++){v.setInt16(44+i*4,pcm(left[i]),true);v.setInt16(46+i*4,pcm(right[i]),true);}
 return out;
}
return {prepareSound,SoundRenderer,wav,maxSeconds};
});
