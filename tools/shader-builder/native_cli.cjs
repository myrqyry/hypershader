'use strict';
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const context = vm.createContext({window:{},console:{warn(){},error(){},log(){}}});
try {
    const op=process.argv[2];
    if(['pipeline-check','pipeline-compile','pipeline-bundle','pipeline-diagnose'].includes(op)){
        const raw=fs.readFileSync(0,'utf8');
        if(raw.length>2_000_000) throw Error('Pipeline document exceeds size limit');
        const authoring=require('./engine/pass_authoring.cjs');
        const input=JSON.parse(raw);
        const ir=authoring.normalize(op==='pipeline-diagnose'?input.source:input);
        if(op==='pipeline-diagnose'){
            const report=require('./engine/pass_diagnostics.cjs').diagnose(authoring.bundle(ir),input.log,input.exitCode);
            process.stdout.write(JSON.stringify(report,null,2)+'\n');
        } else if(op==='pipeline-bundle')process.stdout.write(JSON.stringify(authoring.bundle(ir),null,2)+'\n');
        else process.stdout.write(op==='pipeline-check'?JSON.stringify(ir,null,2)+'\n':authoring.compile(ir));
        return;
    }
    if(!['catalog','validate','compile'].includes(op)) throw Error('Unknown operation');
    for(const name of ['engine/graph.js','nodes/colormap-kernels.js','engine/codegen.js','nodes/catalog.js','nodes/catalog_extended.js','native_bridge.js'])
        vm.runInContext(fs.readFileSync(path.join(__dirname,name),'utf8'),context,{filename:name,timeout:2000});
    const raw=op==='catalog'?'':fs.readFileSync(0,'utf8');
    if(raw.length>2_000_000) throw Error('Graph document exceeds size limit');
    const result=context.window.nativeGraph[op](raw);
    process.stdout.write(result);
}catch(error){process.stderr.write(String(error.message));process.exitCode=1;}
