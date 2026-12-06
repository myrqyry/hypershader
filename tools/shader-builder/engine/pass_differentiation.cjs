'use strict';
// Forward-mode differentiation of the smooth typed module subset. Each
// scalar carries its value and derivatives for every selected component.
const width=t=>t==='float'?1:/^float[234]$/.test(t)?Number(t[5]):0;
const components=n=>n===1?['value']:[...'xyzw'].slice(0,n);
function differentiate(functions,name,args,parameter){
    const fn=functions.get(name);
    if(!fn||!Array.isArray(args)||args.length!==fn.parameters.length)throw Error('unknown function or argument count mismatch');
    const selected=fn.parameters.findIndex(p=>p.name===parameter);
    if(selected<0||!width(fn.parameters[selected].type))throw Error('unknown or unsupported differentiation parameter');
    const n=width(fn.parameters[selected].type);
    let steps=0;
    const constant=v=>({v,d:Array(n).fill(0)});
    const dual=(v,d)=>({v,d});
    const add=(a,b)=>dual(a.v+b.v,a.d.map((v,i)=>v+b.d[i]));
    const sub=(a,b)=>dual(a.v-b.v,a.d.map((v,i)=>v-b.d[i]));
    const mul=(a,b)=>dual(a.v*b.v,a.d.map((v,i)=>v*b.v+a.v*b.d[i]));
    const div=(a,b)=>{
        if(b.v===0)throw Error('division domain: zero denominator');
        return dual(a.v/b.v,a.d.map((v,i)=>(v*b.v-a.v*b.d[i])/(b.v*b.v)));
    };
    const chain=(a,v,s)=>dual(v,a.d.map(d=>d*s));
    const choose=(a,b,lower)=>{
        if(a.v===b.v)throw Error('nondifferentiable min/max boundary');
        return (lower?a.v<b.v:a.v>b.v)?a:b;
    };
    const clamp=(x,a,b)=>{
        if(a.v>=b.v)throw Error('clamp domain: bounds must be ordered');
        return choose(choose(x,a,false),b,true);
    };
    const sqrt=a=>{
        if(a.v<=0)throw Error('sqrt derivative domain: expected positive input');
        const v=Math.sqrt(a.v);return chain(a,v,0.5/v);
    };
    const dot=(a,b)=>a.reduce((s,x,i)=>add(s,mul(x,b[i])),constant(0));
    const pow=(a,b)=>{
        if(a.v<=0)throw Error('pow derivative domain: expected positive base');
        const v=Math.pow(a.v,b.v);
        return dual(v,a.d.map((d,i)=>v*(b.d[i]*Math.log(a.v)+b.v*d/a.v)));
    };
    const unary={
        sin:a=>chain(a,Math.sin(a.v),Math.cos(a.v)),
        cos:a=>chain(a,Math.cos(a.v),-Math.sin(a.v)),
        tan:a=>chain(a,Math.tan(a.v),1/Math.cos(a.v)**2),
        exp:a=>{const v=Math.exp(a.v);return chain(a,v,v);},
        exp2:a=>{const v=2**a.v;return chain(a,v,v*Math.LN2);},
        log:a=>{if(a.v<=0)throw Error('log derivative domain');return chain(a,Math.log(a.v),1/a.v);},
        log2:a=>{if(a.v<=0)throw Error('log2 derivative domain');return chain(a,Math.log2(a.v),1/(a.v*Math.LN2));},
        sqrt,rsqrt:a=>div(constant(1),sqrt(a)),
        asin:a=>{if(Math.abs(a.v)>=1)throw Error('asin derivative domain');return chain(a,Math.asin(a.v),1/Math.sqrt(1-a.v*a.v));},
        acos:a=>{if(Math.abs(a.v)>=1)throw Error('acos derivative domain');return chain(a,Math.acos(a.v),-1/Math.sqrt(1-a.v*a.v));},
        abs:a=>{if(a.v===0)throw Error('nondifferentiable abs boundary');return chain(a,Math.abs(a.v),Math.sign(a.v));},
        saturate:a=>clamp(a,constant(0),constant(1))
    };
    const builtins={
        min:(a,b)=>choose(a,b,true),max:(a,b)=>choose(a,b,false),pow,
        clamp,lerp:(a,b,t)=>add(a,mul(sub(b,a),t)),
        atan2:(y,x)=>{
            const q=x.v*x.v+y.v*y.v;
            if(q===0||y.v===0&&x.v<0)throw Error('atan2 derivative domain or branch cut');
            return dual(Math.atan2(y.v,x.v),y.d.map((d,i)=>(x.v*d-y.v*x.d[i])/q));
        },
        smoothstep:(a,b,x)=>{
            if(a.v>=b.v)throw Error('smoothstep domain: bounds must be ordered');
            const t=div(sub(x,a),sub(b,a));
            if(t.v<=0)return constant(0);
            if(t.v>=1)return constant(1);
            return mul(mul(t,t),sub(constant(3),mul(constant(2),t)));
        }
    };
    const map=(vs,f)=>{
        const count=Math.max(...vs.map(v=>v.length));
        return Array.from({length:count},(_,i)=>f(...vs.map(v=>v[v.length===1?0:i])));
    };
    const input=fn.parameters.map((p,i)=>{
        const w=width(p.type),a=args[i],values=w===1?[a]:a;
        if(!w||!Array.isArray(values)||values.length!==w||!values.every(v=>typeof v==='number'&&Number.isFinite(v)))
            throw Error('invalid or unsupported argument '+p.name);
        return values.map((v,j)=>dual(v,Array.from({length:n},(_,k)=>i===selected&&j===k?1:0)));
    });
    function run(f,values){
        if(!width(f.returns)||f.parameters.some(p=>!width(p.type)))throw Error('unsupported non-float function '+f.name);
        const env=new Map(f.parameters.map((p,i)=>[p.name,values[i]]));
        function visit(node){
            if(++steps>100000)throw Error('differentiation step budget exceeded');
            let out;
            try{
                if(node.kind==='literal'&&node.type!=='bool')out=[constant(node.value)];
                else if(!width(node.type))throw Error('unsupported discrete or non-float operation');
                else if(node.kind==='variable')out=env.get(node.name);
                else if(node.kind==='swizzle'){const a=visit(node.args[0]);out=node.indices.map(i=>a[i]);}
                else if(node.kind==='unary'&&['+','-'].includes(node.op))out=visit(node.args[0]).map(a=>node.op==='-'?chain(a,-a.v,-1):a);
                else if(node.kind==='binary'&&['+','-','*','/'].includes(node.op))out=map(node.args.map(visit),({'+':add,'-':sub,'*':mul,'/':div})[node.op]);
                else if(node.kind==='call'){
                    const vs=node.args.map(visit),op=node.name;
                    if(functions.has(op))out=run(functions.get(op),vs);
                    else if(width(op)){
                        const v=vs.flat();out=v.length===1?Array(width(op)).fill(v[0]):v;
                    }else if(unary[op])out=map(vs,unary[op]);
                    else if(builtins[op])out=map(vs,builtins[op]);
                    else if(op==='dot')out=[dot(...vs)];
                    else if(op==='length')out=[sqrt(dot(vs[0],vs[0]))];
                    else if(op==='normalize'){
                        const len=sqrt(dot(vs[0],vs[0]));out=vs[0].map(a=>div(a,len));
                    }else if(op==='cross'){
                        const [a,b]=vs;out=[sub(mul(a[1],b[2]),mul(a[2],b[1])),sub(mul(a[2],b[0]),mul(a[0],b[2])),sub(mul(a[0],b[1]),mul(a[1],b[0]))];
                    }else if(op==='reflect'){
                        const [a,b]=vs,k=mul(constant(2),dot(a,b));out=a.map((v,i)=>sub(v,mul(k,b[i])));
                    }else throw Error('unsupported derivative operation '+op);
                }else throw Error('unsupported derivative operation '+(node.op??node.kind));
                if(!out||!out.every(x=>Number.isFinite(x.v)&&x.d.every(Number.isFinite)))throw Error('nonfinite derivative or value');
                return out;
            }catch(e){
                if(e.differentiationLocation)throw e;
                const err=Error(f.sourceFile+' '+f.pointer+' column '+node.column+' ('+f.name+'): '+e.message);
                err.differentiationLocation=true;throw err;
            }
        }
        return visit(f.ast);
    }
    const values=run(fn,input);
    return {version:1,function:name,parameter,inputComponents:components(n),outputComponents:components(values.length),
        value:values.length===1?values[0].v:values.map(x=>x.v),jacobian:values.map(x=>x.d),steps,
        method:'forward-mode automatic differentiation; float64 real-valued approximation'};
}
module.exports={differentiate};
