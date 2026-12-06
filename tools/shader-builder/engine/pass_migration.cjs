'use strict';
// Conservative importer for the native filter subset represented by the
// pipeline IR. No arbitrary HLSL parser, preprocessing, or helper inference.
const {normalize,compile}=require('./pass_authoring.cjs');
const fail=message=>{throw Error('migration: '+message);};
const mask=s=>s.replace(/\/\*[\s\S]*?\*\/|\/\/[^\r\n]*/g,m=>m.replace(/[^\r\n]/g,' '));
const compact=s=>s.replace(/\s+/g,'');
const knownUniforms=new Map(Object.entries({
    ViewProj:'float4x4',image:'texture2d',hs_resolution:'float3',hs_graph_output_resolution:'float3',
    hs_graph_frame:'int',hs_time:'float',hs_delta_time:'float',audio_envelope:'float',
    audio_beat_phase:'float',audio_beat_confidence:'float'
}));
const format=['source','rgba16f','rgba32f'];
function decompile(raw){
    if(typeof raw!=='string'||!raw.length||raw.length>2_000_000)fail('invalid source length');
    const source=raw.replace(/\r\n|\r/g,'\n');
    const code=mask(source);
    if(/[#"'\x00]/.test(code)||code.includes('/*'))fail('unsupported directive, literal or comment');
    const uniforms=new Map(),parameters=[],samplers=new Map(),functions=new Map(),techniques=new Map(),descriptors=new Map(),resources=new Map(),annotationRanges=[];
    let pos=0,vertex=false,struct=false;
    const match=re=>re.exec(code.slice(pos));
    const block=(header)=>{
        const open=pos+header[0].length-1;
        let depth=1,i=open+1;
        for(;i<code.length&&depth;i++){if(code[i]==='{')depth++;if(code[i]==='}')depth--;}
        if(depth)fail('unbalanced block at '+pos);
        const b={body:source.slice(open+1,i-1),clean:code.slice(open+1,i-1)};
        pos=i;return b;
    };
    while(pos<code.length){
        const ws=match(/^\s+/);if(ws){pos+=ws[0].length;continue;}
        let m;
        if((m=match(/^uniform\s+(\w+)\s+(\w+)\s*(?:=\s*(-?\d+)\s*)?;/))){
            const [_,type,id,value]=m;
            if(uniforms.has(id))fail('duplicate uniform '+id);
            uniforms.set(id,type);pos+=m[0].length;
            const tail=source.slice(pos,source.indexOf('\n',pos)<0?source.length:source.indexOf('\n',pos));
            if(knownUniforms.has(id)){
                if(type!==knownUniforms.get(id)||value!==undefined)fail('unsupported uniform '+id);
            }else if((m=id.match(/^hs_pass_([a-z][a-z0-9_]{0,23})_(order|width|height|divisor|format|bake)$/))){
                if(type!=='int'||value===undefined)fail('invalid descriptor '+id);
                const desc=descriptors.get(m[1])??{};desc[m[2]]=Number(value);descriptors.set(m[1],desc);
            }else if(id.startsWith('hs_pass_')){
                if(value!==undefined||!['texture2d','float3'].includes(type))fail('invalid resource '+id);
                resources.set(id,type);
            }else{
                if(type!=='float'||value!==undefined)fail('unsupported uniform '+id);
                const comment=tail.match(/^\s*\/\/\s*(.*)$/);
                if(!comment)fail('parameter metadata required for '+id);
                const text=comment[1];const p={name:id,type};let rest=text.trim();
                while(rest){
                    const a=rest.match(/^@(default|min|max|step|label|group)\s+("(?:[^"\n]*)"|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)(?:\s+|$)/);
                    if(!a||Object.hasOwn(p,a[1]))fail('unsupported parameter annotation '+id);
                    const isString=['label','group'].includes(a[1]);
                    if(isString!==a[2].startsWith('"'))fail('invalid parameter annotation '+id);
                    p[a[1]]=isString?a[2].slice(1,-1):Number(a[2]);rest=rest.slice(a[0].length).trim();
                }
                parameters.push(p);annotationRanges.push([pos,pos+tail.length]);
            }
            continue;
        }
        if((m=match(/^sampler_state\s+(\w+)\s*\{/))){
            const b=block(m);const end=match(/^\s*;/);if(!end)fail('sampler missing semicolon');pos+=end[0].length;
            const t=compact(b.clean);
            const a=t.match(/^Filter=(Linear|Point);AddressU=Clamp;AddressV=Clamp;$/);
            if(!a||samplers.has(m[1]))fail('unsupported or duplicate sampler '+m[1]);
            samplers.set(m[1],a[1]==='Linear'?'textureSampler':'dataSampler');continue;
        }
        if((m=match(/^struct\s+VertData\s*\{/))){
            const b=block(m);const end=match(/^\s*;/);if(!end)fail('vertex struct missing semicolon');pos+=end[0].length;
            if(struct||compact(b.clean)!=='float4pos:POSITION;float2uv:TEXCOORD0;')fail('unsupported vertex struct');
            struct=true;continue;
        }
        if((m=match(/^VertData\s+VSDefault\s*\(\s*VertData\s+v\s*\)\s*\{/))){
            const b=block(m);
            if(vertex||compact(b.clean)!=='VertDatao;o.pos=mul(float4(v.pos.xyz,1.0),ViewProj);o.uv=v.uv;returno;')fail('unsupported vertex shader');
            vertex=true;continue;
        }
        if((m=match(/^float4\s+(\w+)\s*\(\s*VertData\s+v\s*\)\s*:\s*TARGET\s*\{/))){
            if(functions.has(m[1]))fail('duplicate function '+m[1]);
            functions.set(m[1],block(m));continue;
        }
        if((m=match(/^technique\s+(\w+)\s*\{/))){
            const b=block(m);
            const a=compact(b.clean).match(/^pass\{vertex_shader=VSDefault\(v\);pixel_shader=(\w+)\(v\);\}$/);
            if(!a||techniques.has(m[1]))fail('unsupported or duplicate technique '+m[1]);
            techniques.set(m[1],a[1]);continue;
        }
        fail('unsupported declaration near '+code.slice(pos,pos+65).split('\n')[0]);
    }
    // Do not silently drop runtime metadata (including effect labels and
    // unsupported annotations). Compiler breadcrumbs are not metadata.
    for(const m of source.matchAll(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g)){
        if(!/@/.test(m[0])||/^\/\/ @pipeline_stage [a-z][a-z0-9_]*$/.test(m[0])||annotationRanges.some(([a,b])=>m.index>=a&&m.index<b))continue;
        fail('unsupported annotation '+m[0].slice(0,80));
    }
    if(!struct||!vertex||!uniforms.has('ViewProj'))fail('missing canonical vertex stage');
    if(!descriptors.size||descriptors.size>8)fail('expected one to eight named passes');
    const ids=[...descriptors.keys()].sort((a,b)=>descriptors.get(a).order-descriptors.get(b).order);
    const expected=new Map();
    for(const id of ids){
        expected.set('hs_pass_'+id,'texture2d');expected.set('hs_pass_'+id+'_previous','texture2d');
        if(resources.has('hs_pass_'+id+'_resolution'))expected.set('hs_pass_'+id+'_resolution','float3');
    }
    if(resources.size!==expected.size||[...expected].some(([k,v])=>resources.get(k)!==v))fail('missing or unknown graph resource');
    const used=new Set();
    function bodyFor(tech,order){
        const fn=techniques.get(tech),f=functions.get(fn);
        if(!f||used.has(fn))fail('missing or duplicate pixel function '+tech);
        used.add(fn);
        // Preserve body text and comments. Rewrite only actual identifier
        // tokens outside comments, never substrings. A later/current alias
        // is equivalent to explicit previous in the native ordered runtime.
        const reads=new Map();let body='',last=0;
        for(const m of f.clean.matchAll(/[A-Za-z_][A-Za-z0-9_]*/g)){
            const token=m[0];let replacement=token;
            const tail=f.clean.slice(m.index+token.length);
            if((token==='textureSampler'||token==='dataSampler')&&!samplers.has(token))fail('undeclared canonical sampler or collision '+token);
            if((knownUniforms.has(token)||token.startsWith('hs_pass_'))&&!uniforms.has(token))fail('undeclared uniform '+token);
            if(samplers.has(token)){
                if(!/^\s*,/.test(tail)||!/\.\s*(?:Sample|SampleLevel)\s*\(\s*$/.test(f.clean.slice(0,m.index)))fail('unsupported sampler reference '+token);
                replacement=samplers.get(token);
            }else if(expected.get(token)==='texture2d'){
                if(!/^\s*\.\s*(?:Sample|SampleLevel|Load)\s*\(/.test(tail))fail('unsupported texture reference '+token);
                const previous=token.endsWith('_previous');
                const id=token.slice(8,previous?-9:undefined);
                const frame=previous||ids.indexOf(id)>=order?'previous':'current';
                replacement='hs_pass_'+id+(frame==='previous'?'_previous':'');
                reads.set(id+':'+frame,{pass:id,frame});
            }
            if(replacement!==token){body+=f.body.slice(last,m.index)+replacement;last=m.index+token.length;}
        }
        body+=f.body.slice(last);
        // Remove only the generator's outer line breaks, preserving exact
        // canonical round trips and embedded body whitespace.
        if(body.startsWith('\n'))body=body.slice(1);
        if(body.endsWith('\n'))body=body.slice(0,-1);
        return {reads:[...reads.values()],body};
    }
    const passes=ids.map((id,i)=>{
        const d=descriptors.get(id);
        if(d.order!==i)fail('pass order must be unique and contiguous');
        if(![0,1,2].includes(d.format??0)||![0,1].includes(d.bake??0))fail('unsupported pass format or bake');
        const fixed=d.width!==undefined||d.height!==undefined;
        if(fixed&&(d.width===undefined||d.height===undefined||(d.divisor??1)!==1))fail('invalid fixed size');
        const size=fixed?{width:d.width,height:d.height}:{divisor:d.divisor??1};
        return {id,size,format:format[d.format??0],bake:d.bake===1,...bodyFor('Pass_'+id,i)};
    });
    const draw=bodyFor('Draw',passes.length);
    if(used.size!==functions.size||techniques.size!==passes.length+1)fail('unsupported or unused function/technique');
    const result={version:1,kind:'pipeline',parameters,passes,draw};
    normalize(result);
    return result;
}
module.exports={decompile};
