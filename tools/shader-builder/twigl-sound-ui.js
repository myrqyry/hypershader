(function(){'use strict';
const $=id=>document.getElementById(id);
const source=$('soundSource'),status=$('soundStatus'),gen=$('generateSound'),play=$('playSound'),stop=$('stopSound'),save=$('wav');
let controller=null,pcm=null,ctx=null,playing=null,animation=null,revision=0;
function update(){play.disabled=!pcm||!!playing||!!controller;stop.disabled=!playing;save.disabled=!pcm||!!controller;gen.textContent=controller?'Cancel generation':'Generate';}
function level(value){window.dispatchEvent(new CustomEvent('twigl-sound-level',{detail:value}));}
function halt(){
 if(playing){const node=playing;playing=null;try{node.stop();}catch(_){}node.disconnect();}
 if(animation!==null)cancelAnimationFrame(animation);animation=null;
 level(Number($('sound').value));update();
}
function stale(){revision++;if(controller)controller.abort();halt();pcm=null;status.textContent='Sound draft changed. Generate again.';update();}
source.oninput=stale;$('soundDuration').oninput=stale;
gen.onclick=async()=>{
 if(controller){controller.abort();return;}
 halt();pcm=null;const current=++revision,abort=new AbortController();controller=abort;update();let renderer;
 try{
  const seconds=Number($('soundDuration').value);
  if(!Number.isInteger(seconds)||seconds<1||seconds>10)throw Error('Duration must be 1–10 seconds');
  status.textContent='Compiling sound shader…';
  renderer=new HSTwiglSound.SoundRenderer(source.value);
  const result=await renderer.render(seconds,48000,{signal:abort.signal,onProgress:p=>{if(current===revision)status.textContent='Generating '+Math.round(p*100)+'%';}});
  if(current===revision){pcm=result;status.textContent='Generated '+seconds+' seconds of stereo PCM at 48 kHz.';}
 }catch(e){if(current===revision)status.textContent=e.message;}finally{renderer?.dispose();controller=null;update();}
};
play.onclick=async()=>{
 if(!pcm||playing)return;
 const current=revision;
 try{
  ctx??=new AudioContext();await ctx.resume();if(!pcm||current!==revision||playing)return;
  const buffer=ctx.createBuffer(2,pcm.left.length,pcm.rate);buffer.copyToChannel(pcm.left,0);buffer.copyToChannel(pcm.right,1);
  const node=ctx.createBufferSource();node.buffer=buffer;
  const gain=ctx.createGain();gain.gain.value=0.2;
  const analyser=ctx.createAnalyser();analyser.fftSize=512;const values=new Float32Array(analyser.fftSize);
  node.connect(gain);gain.connect(analyser);analyser.connect(ctx.destination);playing=node;
  const poll=()=>{if(playing!==node)return;analyser.getFloatTimeDomainData(values);let sum=0;for(const v of values)sum+=v*v;level(Math.sqrt(sum/values.length));animation=requestAnimationFrame(poll);};
  node.onended=()=>{node.disconnect();gain.disconnect();analyser.disconnect();if(playing===node){playing=null;if(animation!==null)cancelAnimationFrame(animation);animation=null;level(Number($('sound').value));update();}};
  node.start();poll();update();
 }catch(e){status.textContent=e.message;halt();}
};
stop.onclick=halt;
save.onclick=()=>{if(!pcm)return;const url=URL.createObjectURL(new Blob([HSTwiglSound.wav(pcm)],{type:'audio/wav'}));const a=document.createElement('a');a.href=url;a.download='twigllab.wav';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);};
update();
})();
