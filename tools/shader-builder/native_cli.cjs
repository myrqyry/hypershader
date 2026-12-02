'use strict';
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const context = vm.createContext({window:{},console:{warn(){},error(){},log(){}}});
try {
    for(const name of ['engine/graph.js','nodes/colormap-kernels.js','engine/codegen.js','nodes/catalog.js','nodes/catalog_extended.js','native_bridge.js'])
        vm.runInContext(fs.readFileSync(path.join(__dirname,name),'utf8'),context,{filename:name,timeout:2000});
    const op=process.argv[2];
    if(!['catalog','validate','compile'].includes(op)) throw Error('Unknown operation');
    const raw=op==='catalog'?'':fs.readFileSync(0,'utf8');
    if(raw.length>2_000_000) throw Error('Graph document exceeds size limit');
    const result=context.window.nativeGraph[op](raw);
    process.stdout.write(result);
}catch(error){process.stderr.write(String(error.message));process.exitCode=1;}
