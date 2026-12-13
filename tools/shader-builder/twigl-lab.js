/* Local-only editor and capture UI. */
(function(){'use strict';
const $=id=>document.getElementById(id),source=$('source'),mode=$('mode'),status=$('status'),nativeStatus=$('nativeStatus'),canvas=$('canvas');
const samples={
 classic:'precision highp float;\nuniform vec2 resolution;\nuniform float time;\nvoid main(){vec2 p=gl_FragCoord.xy/resolution;gl_FragColor=vec4(p,0.5+0.3*sin(time),1.0);}',
 geek:'precision highp float;\nuniform vec2 r;\nuniform float t;\nvoid main(){vec2 p=gl_FragCoord.xy/r;gl_FragColor=vec4(p,0.5+0.3*sin(t),1.0);}',
 geeker:'void main(){vec2 p=gl_FragCoord.xy/r;o=vec4(p,0.5+0.3*sin(t),1.0);}',
 geekest:'vec2 p=(FC.xy-r*0.5)/r.y;\nfloat ring=0.5+0.5*cos(length(p)*40.0-t*3.0);\no=vec4(hsv(ring*0.3+t*0.05,0.8,0.85),1.0);'
};
let preview,draft=null,paused=false,timer=null,previous=performance.now(),recording=null,editRevision=0;
function message(s,error=false){status.textContent=s;status.classList.toggle('error',error);}
function invalidate(){draft=null;$('export').disabled=true;$('copyNative').disabled=true;$('nativeCode').value='';}
function compile(){
 invalidate();
 try{
  if(!preview)throw Error('WebGL2 unavailable');
  const candidate=HSTwigl.prepare(source.value,mode.value);preview.compile(candidate.browser);
  draft=candidate;preview.draw(0);
  message('Preview compiled. Previous-frame history reset.');
  nativeStatus.textContent=candidate.native?'Native export ready for OBS validation.':candidate.nativeError;
  $('export').disabled=!candidate.native;$('copyNative').disabled=!candidate.native;$('nativeCode').value=candidate.native||'';
 }catch(e){message(e.message,true);nativeStatus.textContent='Export disabled for the current draft. Previous successful preview retained.';}
}
function schedule(){editRevision++;invalidate();clearTimeout(timer);if($('live').checked)timer=setTimeout(compile,350);}
function download(blob,name){const a=document.createElement('a');const url=URL.createObjectURL(blob);a.href=url;a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);}
async function load(value){try{
 $('loadShare').disabled=true;
 const current=++editRevision;clearTimeout(timer);
 const hash=value.startsWith('#')?value:new URL(value,location.href).hash;
 const d=hash.startsWith('#twigl=')?HSTwigl.decodeShare(hash):await HSTwigl.loadTwiglUrl(value);
 if(current!==editRevision){message('The draft changed during link retrieval; import discarded.');return;}
 mode.value=d.mode;source.value=d.source;
 if(d.soundSource&&$('soundSource')){$('soundSource').value=d.soundSource;$('soundSource').dispatchEvent(new Event('input'));}
 invalidate();
 message('Link loaded locally. Review source, then Compile.');nativeStatus.textContent='Draft not yet compiled.';
 }catch(e){message(e.message,true);}finally{$('loadShare').disabled=false;}}
try{preview=new TwiglPreview(canvas);}catch(e){message(e.message,true);}
source.value=samples[mode.value];if(location.hash)load(location.hash);else compile();
source.addEventListener('input',schedule);mode.addEventListener('change',schedule);
$('compile').onclick=()=>{clearTimeout(timer);compile();};
$('example').onclick=()=>{editRevision++;source.value=samples[mode.value];compile();};
$('feedback').onclick=()=>{editRevision++;mode.value='geeker';source.value='void main(){vec2 p=gl_FragCoord.xy/r;o=vec4(texture(b,p).rgb*0.94+vec3(0.02,0.01,0.005),1.0);}';compile();};
$('makeShare').onclick=()=>{try{$('share').value=location.href.split('#')[0]+HSTwigl.encodeShare(source.value,mode.value,$('shareSound').checked?$('soundSource').value:undefined);$('share').select();message('Local link ready to copy.');}catch(e){message(e.message,true);}};
$('loadShare').onclick=()=>load($('share').value.trim());
$('file').onchange=async e=>{const file=e.target.files[0];if(!file)return;if(file.size>262144){message('Shader file too large',true);return;}try{const current=++editRevision;const value=await file.text();if(current===editRevision){source.value=value;compile();}}catch(err){message(err.message,true);}finally{e.target.value='';}};
$('copyNative').onclick=async()=>{if(!draft?.native)return;const code=$('nativeCode');code.focus();code.select();try{await navigator.clipboard.writeText(draft.native);message('Native candidate copied. Validate in OBS before applying.');}catch(e){message('Native candidate selected; copy it with your keyboard.');}};
$('export').onclick=()=>{if(draft?.native)download(new Blob([draft.native],{type:'text/plain'}),'twigllab.effect');};
$('pause').onclick=()=>{paused=!paused;$('pause').textContent=paused?'Resume':'Pause';};
$('reset').onclick=()=>{if(preview){preview.reset();preview.draw(0);}};
canvas.addEventListener('pointermove',e=>{if(!preview)return;const r=canvas.getBoundingClientRect();preview.mouse=[(e.clientX-r.left)/r.width*2-1,1-(e.clientY-r.top)/r.height*2];});
$('sound').oninput=e=>{if(preview)preview.sound=Number(e.target.value);};
window.addEventListener('twigl-sound-level',e=>{if(preview)preview.sound=Math.max(0,Math.min(1,Number(e.detail)||0));});
$('png').onclick=()=>canvas.toBlob(b=>{if(b)download(b,'twigllab.png');},'image/png');
$('jpeg').onclick=()=>canvas.toBlob(b=>{if(b)download(b,'twigllab.jpg');},'image/jpeg',.92);
$('webm').disabled=!canvas.captureStream||!globalThis.MediaRecorder||!MediaRecorder.isTypeSupported('video/webm');
$('webm').onclick=()=>{
 if(recording){if(recording.state==='recording')recording.stop();return;}
 let stream,limit;
 try{stream=canvas.captureStream(30);const chunks=[];let bytes=0;
  const recorder=new MediaRecorder(stream,{mimeType:'video/webm'});recording=recorder;
  recorder.ondataavailable=e=>{if(e.data.size){bytes+=e.data.size;chunks.push(e.data);if(bytes>64*1024*1024&&recorder.state==='recording')recorder.stop();}};
  const end=()=>{clearTimeout(limit);stream.getTracks().forEach(t=>t.stop());recording=null;$('webm').textContent='Record WebM';};
  recorder.onstop=()=>{download(new Blob(chunks,{type:'video/webm'}),'twigllab.webm');end();};
  recorder.onerror=()=>{end();message('WebM capture failed',true);};
  recorder.start(500);limit=setTimeout(()=>{if(recorder.state==='recording')recorder.stop();},30000);$('webm').textContent='Stop recording';
 }catch(e){clearTimeout(limit);stream?.getTracks().forEach(t=>t.stop());recording=null;$('webm').textContent='Record WebM';message(e.message,true);}
};
canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();message('WebGL context lost; reload to restart preview.',true);});
function loop(now){const dt=(now-previous)/1000;previous=now;if(preview&&!paused)preview.draw(dt);requestAnimationFrame(loop);}
requestAnimationFrame(loop);
})();
