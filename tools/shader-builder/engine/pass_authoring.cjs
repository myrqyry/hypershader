'use strict';
// Declarative native filter schedule. HLSL bodies remain native code; this
// validates the resource contract, not arbitrary HLSL types or semantics.
const fail=(where,message)=>{const error=Error(where+': '+message);error.where=where;throw error;};
const object=(x)=>x!==null&&typeof x==='object'&&!Array.isArray(x);
function fields(x,allowed,where){
    if(!object(x))fail(where,'expected object');
    for(const k of Object.keys(x))if(!allowed.includes(k))fail(where,'unknown field '+k);
}
const identifier=/^[a-z][a-z0-9_]{0,23}$/;
const reservedSuffix=/(?:_order|_previous|_resolution|_divisor|_format|_bake|_width|_height)$/;
const formats=new Map([['source',0],['rgba16f',1],['rgba32f',2]]);
const reservedWords=new Set('asm bool break case catch cbuffer class const continue default discard do double else enum extern false float float2 float3 float4 float2x2 float3x3 float4x4 for half if in inout int int2 int3 int4 matrix namespace out pass return sampler sampler_state static struct switch technique texture texture2d true typedef uint uint2 uint3 uint4 uniform vector void volatile while'.split(' '));
const numeric=x=>typeof x==='number'&&Number.isFinite(x)&&Math.abs(x)<=1e9;
const builtins=['ViewProj','image','hs_resolution','hs_graph_output_resolution','hs_graph_frame','hs_time','hs_delta_time','audio_envelope','audio_beat_phase','audio_beat_confidence','dataSampler','textureSampler','VertData','VSDefault','v'];
function parameter(p,i){
    const where='parameters['+i+']';
    fields(p,['name','type','default','min','max','step','label','group'],where);
    if(typeof p.name!=='string'||!identifier.test(p.name)||/^(hs_|audio_|pipeline_|lib_)/.test(p.name)||builtins.includes(p.name)||reservedWords.has(p.name))fail(where,'invalid or reserved parameter name');
    if(p.type!=='float')fail(where,'only float parameters supported');
    for(const k of ['default','min','max','step'])if(!numeric(p[k]))fail(where,'invalid '+k);
    if(p.max<=p.min||p.default<p.min||p.default>p.max||p.step<=0||p.step>p.max-p.min)fail(where,'invalid parameter range');
    const result={name:p.name,type:p.type,default:p.default,min:p.min,max:p.max,step:p.step};
    for(const key of ['label','group'])if(p[key]!==undefined){
        if(typeof p[key]!=='string'||!p[key].length||p[key].length>100||/["\\@\r\n\x00-\x1f]/.test(p[key]))fail(where,'invalid '+key);
        result[key]=p[key];
    }
    return result;
}
function size(s,where){
    fields(s,['width','height','divisor'],where);
    if(Object.hasOwn(s,'divisor')){
        if(Object.keys(s).length!==1||![1,2,4,8].includes(s.divisor))fail(where,'size divisor must be 1, 2, 4 or 8 and cannot be combined with fixed size');
        return {divisor:s.divisor};
    }
    if(!['width','height'].every(k=>Number.isInteger(s[k])&&s[k]>=1&&s[k]<=8192))fail(where,'fixed size requires width and height in 1..8192');
    return {width:s.width,height:s.height};
}
// Remove comments, preserving token boundaries. Quoted literals and
// preprocessor directives are deliberately outside the body subset.
function inspectBody(body,where){
    if(typeof body!=='string'||body.length===0||body.length>65536)fail(where,'invalid body length');
    const clean=body.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n\r]*/g,' ');
    if(/[#"']/.test(clean))fail(where,'preprocessor or quoted literals not supported in body');
    if(/\/\*/.test(clean))fail(where,'unterminated comment');
    let braces=0;
    for(const c of clean){
        if(c==='{')braces++;
        if(c==='}'&&--braces<0)fail(where,'unbalanced braces');
    }
    if(braces!==0)fail(where,'unbalanced braces');
    const tokens=new Set(clean.match(/[A-Za-z_][A-Za-z0-9_]*/g)||[]);
    if(!tokens.has('return'))fail(where,'body must return float4');
    return tokens;
}
function normalize(doc){
    fields(doc,['version','kind','parameters','passes','draw'],'pipeline');
    if(doc.version!==1||doc.kind!=='pipeline')fail('pipeline','unsupported version or kind');
    if(!Array.isArray(doc.passes)||doc.passes.length<1||doc.passes.length>8)fail('pipeline','expected one to eight passes');
    const params=doc.parameters===undefined?[]:doc.parameters;
    if(!Array.isArray(params)||params.length>64)fail('pipeline','invalid parameters');
    const parameters=params.map(parameter);
    const paramNames=new Set(parameters.map(p=>p.name));
    if(paramNames.size!==parameters.length)fail('pipeline','duplicate parameter');
    const ids=new Map();
    doc.passes.forEach((p,i)=>{
        const where='passes['+i+']';
        fields(p,['id','size','format','bake','reads','body'],where);
        if(typeof p.id!=='string'||!identifier.test(p.id)||reservedSuffix.test(p.id)||['draw','final'].includes(p.id))fail(where,'invalid or reserved pass id');
        if(ids.has(p.id))fail(where,'duplicate pass id');
        ids.set(p.id,i);
    });
    const resources=new Map();
    for(const id of ids.keys()){
        resources.set('hs_pass_'+id,{pass:id,frame:'current'});
        resources.set('hs_pass_'+id+'_previous',{pass:id,frame:'previous'});
    }
    const resolutions=new Set([...ids.keys()].map(id=>'hs_pass_'+id+'_resolution'));
    function stage(p,order,bake,where){
        if(!Array.isArray(p.reads)||p.reads.length>16)fail(where,'invalid reads');
        if(bake&&p.reads.length)fail(where,'baked pass cannot read graph resources');
        const seen=new Set();
        const reads=p.reads.map((r,i)=>{
            fields(r,['pass','frame'],where+'.reads['+i+']');
            if(!ids.has(r.pass))fail(where,'unknown pass '+r.pass);
            if(r.frame!=='current'&&r.frame!=='previous')fail(where,'invalid read frame');
            if(r.frame==='current'&&ids.get(r.pass)>=order)fail(where,'current read must target an earlier pass; use explicit previous for feedback');
            const key=r.pass+':'+r.frame;
            if(seen.has(key))fail(where,'duplicate read '+key);
            seen.add(key);
            return {pass:r.pass,frame:r.frame};
        });
        const tokens=inspectBody(p.body,where);
        for(const token of tokens){
            const r=resources.get(token);
            if(r&&!seen.has(r.pass+':'+r.frame))fail(where,'undeclared read '+token);
            if(token.startsWith('hs_pass_')&&!r&&!resolutions.has(token))fail(where,'unknown resource '+token);
            if(bake&&(paramNames.has(token)||r||token==='image'||token==='ViewProj'||token.startsWith('audio_')||
                (token.startsWith('hs_')&&token!=='hs_resolution'&&token!=='hs_graph_output_resolution'&&!resolutions.has(token))))
                fail(where,'baked pass references dynamic input '+token);
        }
        for(const r of reads){
            const name='hs_pass_'+r.pass+(r.frame==='previous'?'_previous':'');
            if(!tokens.has(name))fail(where,'declared read not used '+name);
        }
        return {reads,body:p.body};
    }
    const passes=doc.passes.map((p,i)=>{
        const where='passes['+i+'] ('+p.id+')';
        if(!formats.has(p.format))fail(where,'unknown format');
        if(p.bake!==undefined&&typeof p.bake!=='boolean')fail(where,'invalid bake flag');
        const bake=p.bake===true;
        return {id:p.id,order:i,size:size(p.size,where),format:p.format,bake,...stage(p,i,bake,where)};
    });
    fields(doc.draw,['reads','body'],'draw');
    return {version:1,kind:'pipeline',parameters,passes,draw:stage(doc.draw,passes.length,false,'draw')};
}
function number(x){const s=String(x);return /[.eE]/.test(s)?s:s+'.0';}
function bundle(ir,modules=[],derivatives=[]){
    const stages=[],moduleMap=[],derivativeMap=[];
    const lines=['// Generated by hypershader native pipeline compiler. Edit the pipeline source.',
        'uniform float4x4 ViewProj;','uniform texture2d image;','uniform float3 hs_resolution;',
        'uniform float3 hs_graph_output_resolution;','uniform int hs_graph_frame;',
        'uniform float hs_time;','uniform float hs_delta_time;','uniform float audio_envelope;',
        'uniform float audio_beat_phase;','uniform float audio_beat_confidence;'];
    for(const p of ir.parameters)lines.push('uniform float '+p.name+'; // @default '+number(p.default)+' @min '+number(p.min)+' @max '+number(p.max)+' @step '+number(p.step)+['label','group'].filter(k=>p[k]!==undefined).map(k=>' @'+k+' "'+p[k]+'"').join(''));
    for(const p of ir.passes){
        const n='hs_pass_'+p.id;
        lines.push('uniform int '+n+'_order = '+p.order+';');
        for(const [k,v] of Object.entries(p.size))lines.push('uniform int '+n+'_'+k+' = '+v+';');
        lines.push('uniform int '+n+'_format = '+formats.get(p.format)+';',
            'uniform int '+n+'_bake = '+Number(p.bake)+';',
            'uniform texture2d '+n+';','uniform texture2d '+n+'_previous;','uniform float3 '+n+'_resolution;');
    }
    lines.push('sampler_state dataSampler { Filter=Point; AddressU=Clamp; AddressV=Clamp; };',
        'sampler_state textureSampler { Filter=Linear; AddressU=Clamp; AddressV=Clamp; };',
        'struct VertData { float4 pos:POSITION; float2 uv:TEXCOORD0; };',
        'VertData VSDefault(VertData v) { VertData o; o.pos=mul(float4(v.pos.xyz,1.0),ViewProj); o.uv=v.uv; return o; }');
    for(const mod of modules){
        for(const [i,f] of mod.functions.entries()){
            const start=lines.length+1;
            lines.push('// @pipeline_module '+mod.path+' '+f.name,
                f.returns+' '+f.name+'('+f.parameters.map(p=>p.type+' '+p.name).join(', ')+') {',
                'return ('+f.expression.replace(/\r\n|\r|\n/g,' ')+');','}');
            moduleMap.push({path:f.overridePointer?'<pipeline>':mod.path,function:f.name,pointer:f.overridePointer??('/functions/'+i+'/expression'),start,end:lines.length,bodyStart:start+2,bodyEnd:start+2});
        }
    }
    for(const d of derivatives){
        const start=lines.length+1;lines.push(...d.code);
        derivativeMap.push({function:d.request.name,pointer:d.pointer,start,end:lines.length,generated:true,temporaries:d.temporaries,constructedTemporaries:d.constructedTemporaries});
    }
    for(const [i,p] of [...ir.passes, {id:'draw',body:ir.draw.body}].entries()){
        const name=p.id,body=p.body;
        const fn='pipeline_'+(name==='draw'?'final':name);
        const technique=name==='draw'?'Draw':'Pass_'+name;
        const start=lines.length+1;
        lines.push('// @pipeline_stage '+name,'float4 '+fn+'(VertData v):TARGET {');
        const bodyStart=lines.length+1;
        lines.push(...body.split(/\r\n|\r|\n/));
        const bodyEnd=lines.length;
        lines.push('}','technique '+technique+' { pass { vertex_shader=VSDefault(v); pixel_shader='+fn+'(v); } }');
        stages.push({stage:name,technique,pointer:name==='draw'?'/draw/body':'/passes/'+i+'/body',start,end:lines.length,bodyStart,bodyEnd});
    }
    return {version:1,effect:lines.join('\n')+'\n',sourceMap:{version:1,stages,...(moduleMap.length?{modules:moduleMap}:{}),...(derivativeMap.length?{derivatives:derivativeMap}:{})}};
}
function compile(ir){return bundle(ir).effect;}
module.exports={normalize,compile,bundle};
