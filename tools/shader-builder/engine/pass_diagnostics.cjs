'use strict';
// A native compiler can report either original effect coordinates or
// translated backend coordinates. Never treat the latter as source lines.
function diagnose(bundle,log,exitCode){
    if(typeof log!=='string'||log.length>1_000_000||!Number.isInteger(exitCode))throw Error('Invalid native compiler receipt');
    const diagnostics=[],seen=new Set();
    const stages=bundle.sourceMap.stages;
    const modules=[...(bundle.sourceMap.modules??[]),...(bundle.sourceMap.derivatives??[])];
    let stage=null,inBackend=false;
    const add=(code,message,space,line,column,at,severity='error')=>{
        const bodyLine=space==='effect'&&at&&line>=at.bodyStart&&line<=at.bodyEnd?line-at.bodyStart+1:null;
        const record={code,severity,message,coordinateSpace:space,line,column,stage:at?.stage??null,pointer:at?.pointer??null,bodyLine,...(at?.path?{sourceFile:at.path,function:at.function}:{}),...(at?.generated?{generatedFunction:at.function}:{})};
        const key=JSON.stringify(record);
        if(!seen.has(key)){seen.add(key);diagnostics.push(record);}
    };
    const backend=/^(?:\d+:(\d+)\((\d+)\):|\d+\((\d+)\)\s*:)\s*(error|warning)\s*:?\s*(.*)$/i;
    let success=false,failed=false;
    for(const raw of log.split(/\r?\n/)){
        const line=raw.trim();
        if(line.startsWith('PASS: native OBS effect compilation')){success=true;continue;}
        const context=line.match(/^debug: Compiler warnings\/errors for .* \((Pixel|Vertex) shader, technique ([A-Za-z0-9_]+), pass \d+\):$/);
        if(context){
            stage=stages.find(s=>s.technique===context[2])??null;
            if(stage&&(context[1]==='Vertex'||modules.length))stage={...stage,pointer:null};
            inBackend=true;continue;
        }
        const native=line.match(/^FAIL: native OBS effect compilation\s+(.*?\.effect) \((\d+),\s*(\d+)\):\s*(.*)$/);
        if(native){
            failed=true;inBackend=false;
            // This is often the effect parser's end-of-technique location
            // wrapping a driver error. The nested number is not HLSL.
            if(/^Error creating shader:/i.test(native[4]))continue;
            const n=Number(native[2]),c=Number(native[3]);
            add('HS_NATIVE_EFFECT',native[4],'effect',n,c,[...stages,...modules].find(s=>n>=s.start&&n<=s.end)??null);
            continue;
        }
        if(line.startsWith('FAIL: native OBS effect compilation')){failed=true;inBackend=false;continue;}
        if(/^(?:error|info|debug|warning):/.test(line)){inBackend=false;stage=null;continue;}
        const m=line.match(backend);
        if(inBackend&&m){
            const n=Number(m[1]??m[3]),c=m[2]===undefined?null:Number(m[2]);
            add('HS_NATIVE_BACKEND',m[5],'backend',n,c,stage,m[4].toLowerCase());
        }
    }
    const ok=exitCode===0&&success&&!failed&&!diagnostics.some(d=>d.severity==='error');
    if(!ok&&!diagnostics.some(d=>d.severity==='error')){
        add(exitCode===1&&failed?'HS_NATIVE_UNMAPPED':'HS_NATIVE_INFRASTRUCTURE',
            exitCode===124?'Native compiler timed out':exitCode===1&&failed?'Native compiler rejected the effect without a mapped diagnostic':'Native compiler did not return a successful receipt (exit '+exitCode+')',
            null,null,null,null);
    }
    return {version:1,ok,exitCode,diagnostics};
}
module.exports={diagnose};
