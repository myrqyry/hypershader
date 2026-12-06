'use strict';
// Private compilation receipt: source, generated effect and compiler log
// originate from the same invocation. Never writes to a user's effect.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {spawnSync}=require('node:child_process');
const {prepare}=require('./engine/pass_modules.cjs');
const {diagnose}=require('./engine/pass_diagnostics.cjs');
function emit(report){process.stdout.write(JSON.stringify(report,null,2)+'\n');process.exitCode=report.ok?0:1;}
function failure(code,message,extra={},location={}){
    emit({version:1,ok:false,exitCode:null,diagnostics:[{code,severity:'error',message,coordinateSpace:null,line:null,column:null,stage:null,pointer:null,bodyLine:null,...location}],...extra});
}
try{
    const [sourcePath,work,probe,mode]=process.argv.slice(2);
    if(!sourcePath||!work||!probe||!['software','hardware'].includes(mode))throw Error('Invalid checker invocation');
    let generated;
    try{
        const raw=fs.readFileSync(sourcePath,'utf8');
        if(raw.length>2_000_000)throw Error('Pipeline document exceeds size limit');
        generated=prepare(JSON.parse(raw),path.dirname(sourcePath)).generated;
    }catch(error){
        const where=error.where??null;
        const match=where?.match(/^(passes|parameters|derivatives)\[(\d+)\](?: \(([^)]+)\))?(?:\.reads\[(\d+)\])?$/);
        const pointer=match?'/'+match[1]+'/'+match[2]+(match[4]===undefined?'':'/reads/'+match[4]):where==='draw'?'/draw':null;
        failure('HS_PIPELINE_CONTRACT',String(error.message),{},{where,pointer,stage:match?.[3]??(where==='draw'?'draw':null)});return;
    }
    const digest=crypto.createHash('sha256').update(generated.effect).digest('hex');
    const effect=path.join(work,'generated.effect');
    fs.writeFileSync(effect,generated.effect,{flag:'wx'});
    const args=['timeout','25',probe,effect];
    const command=mode==='hardware'?args.shift():'xvfb-run';
    if(mode==='software')args.unshift('-a');
    const result=spawnSync(command,args,{encoding:'utf8',timeout:30000,maxBuffer:1024*1024,env:{...process.env,HOME:path.join(work,'home'),XDG_CONFIG_HOME:path.join(work,'config'),MESA_SHADER_CACHE_DISABLE:'true',...(mode==='software'?{LIBGL_ALWAYS_SOFTWARE:'1'}:{})}});
    const log=(result.stdout||'')+'\n'+(result.stderr||'');
    const exitCode=result.status??(result.error?.code==='ETIMEDOUT'?124:2);
    const receipt=diagnose(generated,log.slice(0,1_000_000),exitCode);
    if(result.error){receipt.ok=false;receipt.diagnostics.push({code:'HS_NATIVE_INFRASTRUCTURE',severity:'error',message:String(result.error.message),coordinateSpace:null,line:null,column:null,stage:null,pointer:null,bodyLine:null});}
    emit({...receipt,effectSha256:digest,buildKey:generated.buildKey,dependencies:generated.dependencies,adapter:log.match(/^info: Loading up OpenGL on adapter (.*)$/m)?.[1]??null});
}catch(error){failure('HS_NATIVE_INFRASTRUCTURE',String(error.message));}
