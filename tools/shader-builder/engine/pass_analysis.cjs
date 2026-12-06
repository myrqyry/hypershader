'use strict';
// Typed AST and bounded numerical interpreter for local expression modules.
// Not an HLSL interpreter: pass bodies and GPU resources remain native.
const width=t=>/^float[234]$/.test(t)?Number(t[5]):1;
const numeric=t=>t==='int'||/^float[234]?$/.test(t);
const floatType=n=>n===1?'float':'float'+n;
const fits=(a,b)=>a===b||(a==='int'&&b==='float');
const scalar=t=>width(t)===1;
const binaryTypes=(a,b)=>{
    if(!numeric(a)||!numeric(b)||(width(a)!==width(b)&&!scalar(a)&&!scalar(b)))throw Error('incompatible numeric operands '+a+', '+b);
    return a==='int'&&b==='int'?'int':floatType(Math.max(width(a),width(b)));
};
const prec=new Map([['||',1],['&&',2],['==',3],['!=',3],['<',4],['>',4],['<=',4],['>=',4],['+',5],['-',5],['*',6],['/',6],['%',6]]);
const unaryMath=new Set('abs acos asin ceil cos exp exp2 floor frac log log2 rsqrt saturate sign sin sqrt tan trunc'.split(' '));
const risky=new Set(['/','%','sqrt','rsqrt','normalize','log','log2','pow','acos','asin','exp','exp2','refract','smoothstep']);
function callType(name,args,functions){
    const t=args.map(a=>a.type);
    const need=(condition,message)=>{if(!condition)throw Error(name+': '+message);};
    if(/^(float[234]?|int|bool)$/.test(name)){
        need(t.length>0&&t.every(numeric),'numeric constructor arguments required');
        const n=t.reduce((s,x)=>s+width(x),0);
        need(n===width(name)||(t.length===1&&scalar(t[0])&&width(name)>1),'constructor component count mismatch');
        return name;
    }
    if(functions.has(name)){
        const f=functions.get(name);
        need(t.length===f.parameters.length&&t.every((v,i)=>fits(v,f.parameters[i].type)),'argument type/count mismatch');
        return f.returns;
    }
    if(unaryMath.has(name)){
        need(t.length===1&&numeric(t[0]),'one numeric argument required');
        return ['abs','sign'].includes(name)?t[0]:floatType(width(t[0]));
    }
    if(name==='dot'||name==='cross'||name==='reflect'){
        need(t.length===2&&numeric(t[0])&&t[0]===t[1]&&!scalar(t[0]),'matching float vectors required');
        if(name==='cross')need(t[0]==='float3','float3 required');
        return name==='dot'?'float':t[0];
    }
    if(name==='refract'){
        need(t.length===3&&numeric(t[0])&&t[0]===t[1]&&!scalar(t[0])&&numeric(t[2])&&scalar(t[2]),'matching vectors and scalar eta required');return t[0];
    }
    if(name==='length'||name==='normalize'){
        need(t.length===1&&numeric(t[0])&&!scalar(t[0]),'one float vector required');
        return name==='length'?'float':t[0];
    }
    if(['atan2','min','max','pow','step'].includes(name)){
        need(t.length===2,'two arguments required');const r=binaryTypes(t[0],t[1]);
        return ['min','max'].includes(name)?r:floatType(width(r));
    }
    if(['clamp','lerp','smoothstep'].includes(name)){
        need(t.length===3,'three arguments required');const r=binaryTypes(binaryTypes(t[0],t[1]),t[2]);
        return name==='clamp'?r:floatType(width(r));
    }
    throw Error('unsupported typed function '+name);
}
function parse(text,parameters,functions){
    const tokens=[],re=/\s+|(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?[fF]?|[A-Za-z_][A-Za-z0-9_]*|==|!=|<=|>=|&&|\|\||[()+*\/%?,:.<>!\-]/gy;
    let p=0;
    while(p<text.length){re.lastIndex=p;const m=re.exec(text);if(!m)throw Error('unsupported token at '+(p+1));if(!/^\s+$/.test(m[0]))tokens.push({s:m[0],column:p+1});p=re.lastIndex;}
    if(tokens.length>1024)throw Error('expression token budget exceeded');
    let i=0,depth=0;const env=new Map(parameters.map(x=>[x.name,x.type]));
    const peek=()=>tokens[i]?.s;
    const take=()=>{if(i>=tokens.length)throw Error('unexpected end of expression');return tokens[i++];};
    const requireToken=s=>{const t=take();if(t.s!==s)throw Error('expected '+s+' at '+t.column);};
    function primary(){
        const token=take(),s=token.s;let n;
        if(s==='('){n=expr(0);requireToken(')');}
        else if(['+','-','!'].includes(s)){
            const a=primary();
            if(s==='!'?a.type!=='bool':!numeric(a.type))throw Error('invalid unary type '+a.type);
            n={kind:'unary',op:s,type:a.type,args:[a],column:token.column};
        }else if(/^(?:\d|\.\d)/.test(s)){
            const type=/^[0-9]+$/.test(s)?'int':'float',v=Number(s.replace(/[fF]$/,''));
            if(!Number.isFinite(v)||type==='int'&&v>2147483647||type==='float'&&!Number.isFinite(Math.fround(v)))throw Error('literal out of range');
            n={kind:'literal',type,value:v,column:token.column};
        }else if(s==='true'||s==='false')n={kind:'literal',type:'bool',value:s==='true',column:token.column};
        else if(peek()==='('){
            take();const args=[];
            if(peek()!==')'){do{args.push(expr(0));if(peek()!==',')break;take();}while(true);}
            requireToken(')');n={kind:'call',name:s,type:callType(s,args,functions),args,column:token.column};
        }else{
            if(!env.has(s))throw Error('unknown identifier '+s);
            n={kind:'variable',name:s,type:env.get(s),column:token.column};
        }
        n={...n,start:token.column-1,end:tokens[i-1].column-1+tokens[i-1].s.length};
        while(peek()==='.'){
            take();const sw=take(),alphabet=/^[xyzw]+$/.test(sw.s)?'xyzw':'rgba';
            if(scalar(n.type)||!(/^[xyzw]{1,4}$|^[rgba]{1,4}$/.test(sw.s))||[...sw.s].some(c=>alphabet.indexOf(c)>=width(n.type)))throw Error('invalid swizzle at '+sw.column);
            n={kind:'swizzle',type:floatType(sw.s.length),indices:[...sw.s].map(c=>alphabet.indexOf(c)),args:[n],column:sw.column,start:n.start,end:sw.column-1+sw.s.length};
        }
        return {...n,start:token.column-1,end:tokens[i-1].column-1+tokens[i-1].s.length};
    }
    function expr(min){
        if(++depth>64)throw Error('expression nesting limit exceeded');
        let a=primary();
        while(prec.has(peek())&&prec.get(peek())>=min){
            const tok=take(),b=expr(prec.get(tok.s)+1);let type;
            if(['&&','||'].includes(tok.s)){
                if(a.type!=='bool'||b.type!=='bool')throw Error('logical operands must be bool');type='bool';
            }else if(['==','!=','<','>','<=','>='].includes(tok.s)){
                if(!(scalar(a.type)&&scalar(b.type))||!(numeric(a.type)&&numeric(b.type)||a.type===b.type&&a.type==='bool'&&['==','!='].includes(tok.s)))throw Error('comparison requires compatible scalars');type='bool';
            }else type=binaryTypes(a.type,b.type);
            a={kind:'binary',op:tok.s,type,args:[a,b],column:tok.column,start:a.start,end:b.end};
        }
        if(min===0&&peek()==='?'){
            const tok=take(),yes=expr(0);requireToken(':');const no=expr(0);
            if(a.type!=='bool'||!(fits(yes.type,no.type)||fits(no.type,yes.type)))throw Error('conditional type mismatch');
            a={kind:'conditional',type:fits(yes.type,no.type)?no.type:yes.type,args:[a,yes,no],column:tok.column,start:a.start,end:no.end};
        }
        depth--;return a;
    }
    const ast=expr(0);if(i!==tokens.length)throw Error('unexpected token '+peek());return ast;
}
function analyze(modules=[]){
    const functions=new Map(),warnings=[];
    for(const mod of modules)for(const [index,f] of mod.functions.entries()){
        const where=mod.path+'.functions['+index+']';
        let ast;
        try{ast=parse(f.expression,f.parameters,functions);if(!fits(ast.type,f.returns))throw Error('return type '+ast.type+' does not match '+f.returns);}
        catch(e){throw Error(where+': '+e.message);}
        const pointer=f.overridePointer??('/functions/'+index+'/expression');
        const entry={...f,ast,modulePath:mod.path,sourceFile:f.overridePointer?"<pipeline>":mod.path,pointer};functions.set(f.name,entry);
        function walk(n){
            const op=n.op??n.name;
            if(risky.has(op))warnings.push({function:f.name,sourceFile:f.overridePointer?"<pipeline>":mod.path,pointer,column:n.column,operation:op,message:'Potential domain, singularity or overflow risk; inspect representative inputs'});
            for(const a of n.args??[])walk(a);
        }
        walk(ast);
    }
    return {functions,warnings};
}
const arr=v=>Array.isArray(v)?v:[v];
const finite=v=>arr(v).every(x=>typeof x==='boolean'||Number.isFinite(x));
const safe=v=>Array.isArray(v)?v.map(safe):typeof v==='boolean'||Number.isFinite(v)?v:null;
const coerce=(v,t)=>t==='bool'?Boolean(v):t==='int'?(Number.isFinite(v)?Math.trunc(v)|0:v):width(t)>1?arr(v).map(Math.fround):Math.fround(v);
function evaluate(functions,name,args){
    const f=functions.get(name);if(!f||!Array.isArray(args)||args.length!==f.parameters.length)throw Error('unknown function or argument count mismatch');
    for(const [i,p] of f.parameters.entries()){
        const a=args[i];
        if(p.type==='bool'?typeof a!=='boolean':width(p.type)>1?!(Array.isArray(a)&&a.length===width(p.type)&&a.every(x=>typeof x==='number'&&Number.isFinite(x))):!(typeof a==='number'&&Number.isFinite(a)&&(p.type!=='int'||Number.isInteger(a)&&a>=-2147483648&&a<=2147483647)))throw Error('invalid argument '+p.name);
    }
    const trace=[],events=[];let steps=0,truncated=false,eventTruncated=false;
    const map=(vs,fn)=>{const n=Math.max(...vs.map(v=>arr(v).length));const r=Array.from({length:n},(_,i)=>fn(...vs.map(v=>Array.isArray(v)?v[i]:v)));return n===1?r[0]:r;};
    const dot=(a,b)=>a.reduce((s,x,i)=>Math.fround(s+Math.fround(x*b[i])),0);
    const unary={abs:Math.abs,acos:Math.acos,asin:Math.asin,ceil:Math.ceil,cos:Math.cos,exp:Math.exp,exp2:x=>2**x,floor:Math.floor,frac:x=>x-Math.floor(x),log:Math.log,log2:Math.log2,rsqrt:x=>1/Math.sqrt(x),saturate:x=>Math.max(0,Math.min(1,x)),sign:Math.sign,sin:Math.sin,sqrt:Math.sqrt,tan:Math.tan,trunc:Math.trunc};
    const arithmetic={'+':(a,b)=>a+b,'-':(a,b)=>a-b,'*':(a,b)=>a*b,'/':(a,b)=>a/b,'%':(a,b)=>a%b,'==':(a,b)=>a===b,'!=':(a,b)=>a!==b,'<':(a,b)=>a<b,'>':(a,b)=>a>b,'<=':(a,b)=>a<=b,'>=':(a,b)=>a>=b};
    function run(fn,values){
        const env=new Map(fn.parameters.map((p,i)=>[p.name,coerce(values[i],p.type)]));
        function visit(n){
            if(++steps>100000)throw Error('CPU evaluation step budget exceeded');
            let value;
            if(n.kind==='literal')value=n.value;
            else if(n.kind==='variable')value=env.get(n.name);
            else if(n.kind==='conditional')value=visit(n.args[0])?visit(n.args[1]):visit(n.args[2]);
            else if(n.kind==='swizzle'){const v=visit(n.args[0]);value=n.indices.map(i=>v[i]);if(n.indices.length===1)value=value[0];}
            else if(n.kind==='unary'){const a=visit(n.args[0]);value=map([a],x=>n.op==='!'?!x:n.op==='-'?-x:x);}
            else if(n.kind==='binary'){
                const a=visit(n.args[0]);
                value=n.op==='&&'?a&&visit(n.args[1]):n.op==='||'?a||visit(n.args[1]):map([a,visit(n.args[1])],arithmetic[n.op]);
            }else{
                const vs=n.args.map(visit),op=n.name;
                if(functions.has(op))value=run(functions.get(op),vs);
                else if(/^(float[234]?|int|bool)$/.test(op)){
                    const flat=vs.flatMap(arr);value=width(op)===1?flat[0]:flat.length===1?Array(width(op)).fill(flat[0]):flat;
                }else if(unary[op])value=map(vs,unary[op]);
                else if(op==='dot')value=dot(...vs);
                else if(op==='length')value=Math.sqrt(dot(vs[0],vs[0]));
                else if(op==='normalize')value=vs[0].map(x=>x/Math.sqrt(dot(vs[0],vs[0])));
                else if(op==='cross'){const [a,b]=vs;value=[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];}
                else if(op==='reflect'){const [a,b]=vs;const k=2*dot(a,b);value=a.map((x,i)=>x-k*b[i]);}
                else if(op==='refract'){const [a,b,e]=vs,d=dot(a,b),k=1-e*e*(1-d*d);value=k<0?a.map(()=>0):a.map((x,i)=>e*x-(e*d+Math.sqrt(k))*b[i]);}
                else value=map(vs,{atan2:Math.atan2,min:Math.min,max:Math.max,pow:Math.pow,step:(a,b)=>b<a?0:1,clamp:(x,a,b)=>Math.min(Math.max(x,a),b),lerp:(a,b,t)=>a+(b-a)*t,smoothstep:(a,b,x)=>{const t=Math.max(0,Math.min(1,(x-a)/(b-a)));return t*t*(3-2*t);}}[op]);
            }
            value=coerce(value,n.type);
            const entry={function:fn.name,sourceFile:fn.sourceFile,pointer:fn.pointer,column:n.column,operation:n.op??n.name??n.kind,type:n.type,value:safe(value)};
            if(trace.length<1024)trace.push(entry);else truncated=true;
            if(!finite(value)){if(events.length<256)events.push({...entry,code:'HS_NONFINITE'});else eventTruncated=true;}
            return value;
        }
        return coerce(visit(fn.ast),fn.returns);
    }
    const value=run(f,args);
    return {version:1,function:name,type:f.returns,value:safe(value),finite:finite(value)&&events.length===0&&!eventTruncated,events,trace,steps,traceTruncated:truncated,eventsTruncated:eventTruncated,precision:'float32 approximate; CPU expression subset'};
}
function inspect(ir,generated,w,h,bpp){
    if(!Number.isInteger(w)||!Number.isInteger(h)||w<1||h<1||w>16384||h>16384||![4,8].includes(bpp))throw Error('invalid inspection dimensions/source bytes per pixel');
    const a=analyze(ir.modules);
    const resources=ir.passes.map(p=>{
        const width=p.size.width??Math.ceil(w/p.size.divisor),height=p.size.height??Math.ceil(h/p.size.divisor),bytesPerPixel=p.format==='rgba32f'?16:p.format==='rgba16f'?8:bpp;
        return {id:p.id,width,height,format:p.format,bytesPerPixel,historyBytes:width*height*bytesPerPixel*2,bake:p.bake};
    });
    const nodes=[...ir.passes.map(p=>({id:p.id,kind:'pass',order:p.order,size:p.size,format:p.format,bake:p.bake})),{id:'draw',kind:'draw',order:ir.passes.length}];
    const edges=[...ir.passes.map(p=>[p.id,p.reads]),['draw',ir.draw.reads]].flatMap(([id,reads])=>reads.map(r=>({from:r.pass,to:id,frame:r.frame})));
    const historyBytes=resources.reduce((s,r)=>s+r.historyBytes,0),logicalBytes=historyBytes+3*w*h*bpp+4,budgetBytes=512*1024*1024;
    return {version:1,buildKey:generated.buildKey,...(generated.optimization?{optimization:generated.optimization}:{}),parameters:ir.parameters,...(ir.derivatives?{derivatives:ir.derivatives}:{}),graph:{nodes,edges},resources,historyBytes,logicalBytes,budgetBytes,withinBudget:logicalBytes<=budgetBytes,functions:[...a.functions.values()].map(f=>({name:f.name,returnType:f.returns,parameters:f.parameters,sourceFile:f.sourceFile,pointer:f.pointer,ast:f.ast})),warnings:a.warnings};
}
module.exports={analyze,evaluate,inspect};
