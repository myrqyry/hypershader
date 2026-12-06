'use strict';
// Small, local expression libraries. No arbitrary HLSL includes, macros,
// globals or resource declarations; arguments must carry all live inputs.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {normalize,bundle}=require('./pass_authoring.cjs');
const hash=x=>crypto.createHash('sha256').update(x).digest('hex');
const types=new Set(['float','float2','float3','float4','int','bool']);
const math=new Set('abs acos asin atan2 ceil clamp cos cross dot exp exp2 floor frac length lerp log log2 max min normalize pow reflect refract rsqrt saturate sign sin smoothstep sqrt step tan trunc'.split(' '));
const name=/^lib_[a-z][a-z0-9_]{0,39}$/;
const argName=/^[a-z][a-z0-9_]{0,23}$/;
const keyword=new Set('if else for while return true false uniform static const struct technique pass discard in out inout void switch case default break continue do sampler_state texture2d'.split(' '));
const fail=(where,message)=>{const e=Error(where+': '+message);e.where=where;throw e;};
function fields(o,keys,where){
    if(!o||typeof o!=='object'||Array.isArray(o))fail(where,'expected object');
    for(const key of Object.keys(o))if(!keys.includes(key))fail(where,'unknown field '+key);
}
function imports(list,where){
    if(list===undefined)return [];
    if(!Array.isArray(list)||list.length>32)fail(where,'expected at most 32 imports');
    return list.map(x=>{
        if(typeof x!=='string'||x.length>240||!x.endsWith('.json')||!x.split('/').every(s=>/^[A-Za-z0-9_-][A-Za-z0-9_.-]*$/.test(s)&&s!=='.'&&s!=='..'))
            fail(where,'invalid relative module path');
        return x;
    });
}
function expression(value,allowed,where){
    if(typeof value!=='string'||!value.trim()||value.length>4096)fail(where,'invalid expression length');
    // Token-level subset; native compilation remains the type/syntax authority.
    const re=/\s+|(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?[fF]?|[A-Za-z_][A-Za-z0-9_]*|==|!=|<=|>=|&&|\|\||[()+*\/%?,:.<>!\-]/gy;
    let pos=0,previous='',depth=0;
    while(pos<value.length){
        re.lastIndex=pos;const m=re.exec(value);
        if(!m)fail(where,'unsupported expression token at '+(pos+1));
        const token=m[0];pos=re.lastIndex;
        if(/^\s+$/.test(token))continue;
        if(token==='(')depth++;
        if(token===')'&&--depth<0)fail(where,'unbalanced expression parentheses');
        if(/^[A-Za-z_]/.test(token)){
            if(previous==='.'&&!/^(?:[xyzw]{1,4}|[rgba]{1,4})$/.test(token))fail(where,'invalid swizzle '+token);
            else if(previous!=='.'&&!allowed.has(token))fail(where,'unknown or dynamic identifier '+token);
        }
        // Prevent comment openers and increment/decrement from crossing
        // the intended pure expression subset.
        if((previous==='/'&&(token==='/'||token==='*'))||(previous==='+'&&token==='+')||(previous==='-'&&token==='-'))fail(where,'unsupported expression operator');
        previous=token;
    }
    if(depth!==0)fail(where,'unbalanced expression parentheses');
    return value;
}
function readOverrides(doc){
    const items=doc?.expressionOverrides;
    const result=new Map();
    if(items===undefined)return result;
    if(!Array.isArray(items)||items.length>128)fail('expressionOverrides','expected at most 128 entries');
    for(const [i,o] of items.entries()){
        const where='expressionOverrides['+i+']';
        fields(o,['function','sourceSha256','expression'],where);
        if(typeof o.function!=='string'||!name.test(o.function)||typeof o.sourceSha256!=='string'||!/^[a-f0-9]{64}$/.test(o.sourceSha256))fail(where,'invalid function or source digest');
        if(result.has(o.function))fail(where,'duplicate override');
        result.set(o.function,{...o,pointer:"/expressionOverrides/"+i+"/expression"});
    }
    return result;
}
function resolve(doc,root){
    const overrides=readOverrides(doc);
    const list=imports(doc?.imports,'imports');
    if(list.length&&!root)fail('imports','explicit local --root required');
    const dependencies=[],modules=[],active=new Set(),loaded=new Map(),names=new Set();
    const base=list.length?fs.realpathSync(root):null;
    let total=0,count=0;
    function visit(rel){
        if(active.has(rel))fail(rel,'module dependency cycle');
        if(loaded.has(rel))return loaded.get(rel);
        if(loaded.size+active.size>=32||active.size>=16)fail(rel,'module count or depth exceeded');
        let file=base;
        for(const segment of rel.split('/')){
            file=path.join(file,segment);
            let stat;try{stat=fs.lstatSync(file);}catch(e){fail(rel,'missing module path');}
            if(stat.isSymbolicLink())fail(rel,'symlink module path rejected');
        }
        const stat=fs.statSync(file);
        if(!stat.isFile()||stat.size>65536)fail(rel,'module must be a regular file of at most 64 KiB');
        const raw=fs.readFileSync(file),digest=hash(raw);
        total+=raw.length;if(raw.length>65536||total>524288)fail(rel,'module byte budget exceeded');
        let mod;try{mod=JSON.parse(raw.toString('utf8'));}catch(e){fail(rel,'invalid JSON module');}
        fields(mod,['version','kind','imports','functions'],rel);
        if(mod.version!==1||mod.kind!=='module'||!Array.isArray(mod.functions)||mod.functions.length>32)fail(rel,'invalid module contract');
        active.add(rel);
        const visible=new Set();
        for(const child of imports(mod.imports,rel))for(const n of visit(child))visible.add(n);
        const functions=[];
        for(const [i,f] of mod.functions.entries()){
            const where=rel+'.functions['+i+']';
            fields(f,['name','returns','parameters','expression'],where);
            if(typeof f.name!=='string'||!name.test(f.name)||!types.has(f.returns))fail(where,'invalid function name or type');
            if(names.has(f.name))fail(where,'duplicate function '+f.name);
            if(++count>128||!Array.isArray(f.parameters)||f.parameters.length>8)fail(where,'function/parameter count exceeded');
            const allowed=new Set([...types,...math,...visible,'true','false']);
            const args=new Set();
            for(const p of f.parameters){
                fields(p,['name','type'],where);
                if(typeof p.name!=='string'||!argName.test(p.name)||/^(hs_|audio_|lib_|pipeline_)/.test(p.name)||keyword.has(p.name)||allowed.has(p.name)||args.has(p.name)||!types.has(p.type))fail(where,'invalid or duplicate parameter');
                args.add(p.name);allowed.add(p.name);
            }
            let expr=expression(f.expression,allowed,where);
            const override=overrides.get(f.name);
            if(override){
                if(override.sourceSha256!==digest)fail(where,'stale expression override; imported module changed');
                expr=expression(override.expression,allowed,where+' override');
                overrides.delete(f.name);
            }
            names.add(f.name);visible.add(f.name);
            functions.push({name:f.name,returns:f.returns,parameters:f.parameters.map(p=>({name:p.name,type:p.type})),expression:expr,...(override?{overridePointer:override.pointer}:{})});
        }
        active.delete(rel);loaded.set(rel,visible);
        dependencies.push({path:rel,sha256:digest});modules.push({path:rel,functions});
        return visible;
    }
    for(const rel of list)visit(rel);
    if(overrides.size)fail("expressionOverrides","unknown imported function "+overrides.keys().next().value);
    if(doc?.expressionOverrides?.length)require("./pass_analysis.cjs").analyze(modules);
    return {dependencies,modules};
}
function prepareInputs(doc,root){
    const {dependencies,modules}=resolve(doc,root);
    const input={...doc};delete input.imports;delete input.derivatives;delete input.optimization;delete input.expressionOverrides;
    const ir=normalize(input);
    return {ir,modules,dependencies,derivativeRequests:doc.derivatives,optimizationMode:doc.optimization};
}
function generateFromInputs({ir,modules,dependencies,derivativeRequests,optimizationMode}){
    const derivatives=require('./pass_derivative_emission.cjs').emitDerivatives(derivativeRequests,modules);
    const optimized=require('./pass_optimization.cjs').optimize(modules,optimizationMode);
    const generated=bundle(ir,optimized.modules,derivatives);
    const buildKey=hash(JSON.stringify({abi:'hs-pipeline-modules-1',effect:hash(generated.effect),dependencies}));
    return {ir:modules.length||derivatives.length||optimized.optimization?{...ir,modules,dependencies,buildKey,...(optimized.optimization?{optimization:optimized.optimization}:{}),...(derivatives.length?{derivatives:derivatives.map(d=>d.request)}:{})}:ir,generated:{...generated,dependencies,buildKey,...(optimized.optimization?{optimization:optimized.optimization}:{})}};
}
function prepare(doc,root){return generateFromInputs(prepareInputs(doc,root));}
module.exports={prepare,prepareInputs,generateFromInputs};
