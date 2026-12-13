'use strict';
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const context = vm.createContext({window:{},console:{warn(){},error(){},log(){}}});
try {
    const op=process.argv[2];
    if(op==='pipeline-import-mpv'){
        if(process.argv.length!==3)throw Error('Unexpected import arguments');
        const doc=require('./engine/pass_mpv.cjs').convert(fs.readFileSync(0,'utf8'));
        process.stdout.write(JSON.stringify(doc,null,2)+'\n');
        return;
    }
    if(op==='pipeline-decompile'){
        if(process.argv.length!==3)throw Error('Unexpected migration arguments');
        const raw=fs.readFileSync(0,'utf8');
        const doc=require('./engine/pass_migration.cjs').decompile(raw);
        process.stdout.write(JSON.stringify(doc,null,2)+'\n');
        return;
    }
    if(['pipeline-check','pipeline-compile','pipeline-bundle','pipeline-diagnose','pipeline-inspect','pipeline-evaluate','pipeline-variant','pipeline-differentiate','pipeline-expression-graph','pipeline-expression-edit'].includes(op)){
        const raw=fs.readFileSync(0,'utf8');
        if(raw.length>2_000_000) throw Error('Pipeline document exceeds size limit');
        const args=process.argv.slice(3),options={};
        for(let i=0;i<args.length;i+=2){
            if(!['--root','--cache'].includes(args[i])||!args[i+1]||args[i+1].startsWith('--')||Object.hasOwn(options,args[i]))throw Error('Expected optional --root DIRECTORY and --cache DIRECTORY');
            options[args[i]]=args[i+1];
        }
        const input=JSON.parse(raw),root=options['--root'];
        if(options['--cache']){
            if(!['pipeline-bundle','pipeline-compile'].includes(op))throw Error('Cache only supports pipeline-bundle and pipeline-compile');
            const generated=require('./engine/pass_cache.cjs').prepareCached(input,root,options['--cache']);
            process.stdout.write(op==='pipeline-bundle'?JSON.stringify(generated,null,2)+'\n':generated.effect);
            return;
        }
        if(op==='pipeline-expression-graph'||op==='pipeline-expression-edit'){
            const engine=require('./engine/pass_expression_graph.cjs');
            const result=op==='pipeline-expression-graph'?engine.graph(input.source,root,input.function):engine.editGraph(input.source,root,input.function,input.revision,input.edit);
            process.stdout.write(JSON.stringify(result,null,2)+'\n');return;
        }
        const {ir,generated}=require('./engine/pass_modules.cjs').prepare(['pipeline-diagnose','pipeline-inspect','pipeline-evaluate','pipeline-variant','pipeline-differentiate'].includes(op)?input.source:input,root);
        if(op==='pipeline-differentiate'){
            const {analyze}=require('./engine/pass_analysis.cjs');
            const {differentiate}=require('./engine/pass_differentiation.cjs');
            process.stdout.write(JSON.stringify(differentiate(analyze(ir.modules).functions,input.function,input.args,input.parameter),null,2)+'\n');
        } else if(op==='pipeline-variant'){
            const source=structuredClone(input.source);
            const overrides=input.overrides;
            if(!overrides||typeof overrides!=='object'||Array.isArray(overrides))throw Error('Variant overrides must be an object');
            for(const [id,value] of Object.entries(overrides)){
                const p=source.passes.find(p=>p.id===id);
                if(!p||p.bake||p.size.divisor===undefined||!value||Object.keys(value).length!==1||!value.size||Object.keys(value.size).length!==1||![1,2,4,8].includes(value.size.divisor))throw Error('Variant can only change the divisor of a live relative-size pass: '+id);
                p.size={divisor:value.size.divisor};
            }
            require('./engine/pass_modules.cjs').prepare(source,root);
            process.stdout.write(JSON.stringify(source,null,2)+'\n');
        } else if(op==='pipeline-inspect'||op==='pipeline-evaluate'){
            const analysis=require('./engine/pass_analysis.cjs');
            const report=op==='pipeline-inspect'?analysis.inspect(ir,generated,input.width,input.height,input.sourceBytesPerPixel):analysis.evaluate(analysis.analyze(ir.modules).functions,input.function,input.args);
            process.stdout.write(JSON.stringify(report,null,2)+'\n');
        } else if(op==='pipeline-diagnose'){
            const report=require('./engine/pass_diagnostics.cjs').diagnose(generated,input.log,input.exitCode);
            process.stdout.write(JSON.stringify(report,null,2)+'\n');
        } else if(op==='pipeline-bundle')process.stdout.write(JSON.stringify(generated,null,2)+'\n');
        else process.stdout.write(op==='pipeline-check'?JSON.stringify(ir,null,2)+'\n':generated.effect);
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
