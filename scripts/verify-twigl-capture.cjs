// Real wall-clock capture test. Virtual time produces header-only WebM blobs.
const fs=require('node:fs/promises');
const path=require('node:path');
const {spawn,execFileSync}=require('node:child_process');
const assert=require('node:assert/strict');
const [browser,profile,url]=process.argv.slice(2);
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
async function main(){
 const proc=spawn(browser,['--headless=new','--no-sandbox','--disable-dev-shm-usage','--disable-background-networking','--enable-unsafe-swiftshader','--use-gl=angle','--use-angle=swiftshader','--remote-debugging-port=0','--remote-debugging-address=127.0.0.1','--user-data-dir='+profile,url],{stdio:'ignore'});
 let ws;
 try{
  let port;for(let i=0;i<100;i++){try{port=(await fs.readFile(path.join(profile,'DevToolsActivePort'),'utf8')).split('\n')[0];break;}catch(_){await sleep(100);}}
  assert.ok(port,'DevTools port missing');
  let target;for(let i=0;i<60;i++){const list=await (await fetch('http://127.0.0.1:'+port+'/json/list')).json();target=list.find(t=>t.type==='page'&&t.url===url);if(target)break;await sleep(100);}
  assert.ok(target,'Capture fixture page missing');
  ws=new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((resolve,reject)=>{ws.addEventListener('open',resolve,{once:true});ws.addEventListener('error',reject,{once:true});});
  let next=0;
  function evaluate(expression){return new Promise((resolve,reject)=>{
   const id=++next;
   const timer=setTimeout(()=>{ws.removeEventListener('message',onMessage);reject(Error('CDP evaluation timeout'));},5000);
   function onMessage(e){const m=JSON.parse(e.data);if(m.id!==id)return;clearTimeout(timer);ws.removeEventListener('message',onMessage);if(m.error)reject(Error(m.error.message));else resolve(m.result.result.value);}
   ws.addEventListener('message',onMessage);ws.send(JSON.stringify({id,method:'Runtime.evaluate',params:{expression,returnByValue:true}}));
  });}
  let result;
  for(let i=0;i<100;i++){result=await evaluate("document.getElementById('result')?.textContent");if(result&&result!=='PENDING')break;await sleep(100);}
  console.log('twigl-capture-smoke.html '+result);
  assert.ok(result?.startsWith('PASS:'),'Actual video capture failed');
  const video=Buffer.from(await evaluate('window.captureBase64'),'base64');
  const output=path.join(profile,'capture.webm');await fs.writeFile(output,video);
  const probe=JSON.parse(execFileSync('ffprobe',['-v','error','-count_frames','-select_streams','v:0','-show_entries','stream=width,height,nb_read_frames,codec_name','-of','json',output],{encoding:'utf8'}));
  const stream=probe.streams[0];
  assert.equal(stream.width,64);assert.equal(stream.height,64);assert.ok(Number(stream.nb_read_frames)>=2,'WebM has no rendered frame sequence');
  console.log('WEBM_DECODE frames='+stream.nb_read_frames+' codec='+stream.codec_name+' PASS=1');

 }finally{ws?.close();proc.kill('SIGTERM');await Promise.race([new Promise(r=>proc.once('exit',r)),sleep(1000)]);}
}
main().catch(e=>{console.error(e);process.exitCode=1;});
