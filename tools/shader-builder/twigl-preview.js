/* Standalone browser renderer; never part of OBS render loop. */
(function(root){'use strict';
class TwiglPreview {
 constructor(canvas){
  this.canvas=canvas;const gl=this.gl=canvas.getContext('webgl2',{alpha:false,preserveDrawingBuffer:true,antialias:false});
  if(!gl)throw Error('WebGL2 unavailable');
  this.vertex='#version 300 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.0-1.0,0.0,1.0);}';
  this.program=null;this.frame=0;this.elapsed=0;this.mouse=[0,0];this.sound=0;this.targets=[];this.readIndex=0;
  this.vao=gl.createVertexArray();gl.bindVertexArray(this.vao);
  this.allocate();
 }
 compile(source){
  const gl=this.gl;
  const build=(type,code)=>{
   const shader=gl.createShader(type);gl.shaderSource(shader,code);gl.compileShader(shader);
   if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS)){const error=gl.getShaderInfoLog(shader);gl.deleteShader(shader);throw Error(error||'Shader compilation failed');}
   return shader;
  };
  let v,f,p;
  try{
   v=build(gl.VERTEX_SHADER,this.vertex);f=build(gl.FRAGMENT_SHADER,source);p=gl.createProgram();gl.attachShader(p,v);gl.attachShader(p,f);gl.linkProgram(p);
   if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(p)||'Program link failed');
   if(this.program)gl.deleteProgram(this.program);this.program=p;p=null;
   this.locations={};
   for(const n of ['resolution','mouse','time','frame','sound','backbuffer','r','m','t','f','s','b'])this.locations[n]=gl.getUniformLocation(this.program,n);
   this.reset();
  }finally{if(v)gl.deleteShader(v);if(f)gl.deleteShader(f);if(p)gl.deleteProgram(p);}
 }
 allocate(){
  const gl=this.gl,w=this.canvas.width,h=this.canvas.height;
  if(w<1||h<1||w>2048||h>2048)throw Error('Preview dimensions must be 1–2048');
  for(const t of this.targets){gl.deleteTexture(t.texture);gl.deleteFramebuffer(t.fb);}
  this.targets=[];
  for(let i=0;i<2;i++){
   const texture=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,texture);
   gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,w,h,0,gl.RGBA,gl.UNSIGNED_BYTE,null);
   for(const k of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,gl.LINEAR);
   for(const k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);
   const fb=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,fb);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
   if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE){gl.deleteTexture(texture);gl.deleteFramebuffer(fb);throw Error('Feedback framebuffer incomplete');}
   this.targets.push({texture,fb});
  }
  this.reset();
 }
 reset(){
  const gl=this.gl;this.frame=0;this.elapsed=0;this.readIndex=0;
  for(const t of this.targets){gl.bindFramebuffer(gl.FRAMEBUFFER,t.fb);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT);}
  gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);
 }
 draw(dt=0){
  const gl=this.gl;if(!this.program||gl.isContextLost())return false;
  const w=this.canvas.width,h=this.canvas.height,write=1-this.readIndex;
  gl.useProgram(this.program);gl.bindVertexArray(this.vao);gl.viewport(0,0,w,h);
  const uni=(names,fn,...args)=>{for(const n of names)if(this.locations[n]!==null)gl[fn](this.locations[n],...args);};
  uni(['resolution','r'],'uniform2f',w,h);uni(['mouse','m'],'uniform2f',...this.mouse);
  uni(['time','t'],'uniform1f',this.elapsed);uni(['frame','f'],'uniform1f',this.frame);
  uni(['sound','s'],'uniform1f',this.sound);uni(['backbuffer','b'],'uniform1i',0);
  gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,this.targets[this.readIndex].texture);
  gl.bindFramebuffer(gl.FRAMEBUFFER,this.targets[write].fb);gl.drawArrays(gl.TRIANGLES,0,3);
  gl.bindFramebuffer(gl.READ_FRAMEBUFFER,this.targets[write].fb);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,null);
  gl.blitFramebuffer(0,0,w,h,0,0,w,h,gl.COLOR_BUFFER_BIT,gl.NEAREST);
  gl.bindFramebuffer(gl.FRAMEBUFFER,null);this.readIndex=write;this.frame++;this.elapsed+=Math.max(0,Math.min(0.25,dt));return true;
 }
 dispose(){const gl=this.gl;if(this.program)gl.deleteProgram(this.program);for(const t of this.targets){gl.deleteTexture(t.texture);gl.deleteFramebuffer(t.fb);}gl.deleteVertexArray(this.vao);this.targets=[];this.program=null;}
}
root.TwiglPreview=TwiglPreview;
})(globalThis);
