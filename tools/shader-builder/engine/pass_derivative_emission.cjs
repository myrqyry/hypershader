'use strict';
// Lower a selected Jacobian row into scalar, straight-line native shader
// code. Identical pure expressions share a temporary; no fast-math
// identities, reassociation or runtime domain guards are introduced.
const {analyze}=require('./pass_analysis.cjs');
const width=t=>t==='float'?1:/^float[234]$/.test(t)?Number(t[5]):0;
const type=n=>n===1?'float':'float'+n;
const axes='xyzw';
function emitDerivatives(requests,modules){
    if(requests===undefined)return [];
    if(!Array.isArray(requests)||requests.length>16)throw Error('derivatives: expected at most 16 declarations');
    if(!requests.length)return [];
    const {functions}=analyze(modules);
    const names=new Set(functions.keys());
    let total=0;
    return requests.map((r,index)=>{
        const where='derivatives['+index+']';
        const fail=m=>{const e=Error(where+': '+m);e.where=where;throw e;};
        if(!r||typeof r!=='object'||Array.isArray(r))fail('expected object');
        if(Object.keys(r).some(k=>!['name','function','parameter','component'].includes(k)))fail('unknown field');
        if(typeof r.name!=='string'||!/^lib_d_[a-z][a-z0-9_]{0,33}$/.test(r.name))fail('invalid derivative name (lib_d_ prefix required)');
        if(names.has(r.name))fail('duplicate function name '+r.name);
        names.add(r.name);
        const fn=functions.get(r.function);
        if(!fn||!width(fn.returns)||fn.parameters.some(p=>!width(p.type)))fail('unknown or unsupported float function');
        const selected=fn.parameters.findIndex(p=>p.name===r.parameter);
        if(selected<0)fail('unknown parameter');
        const n=width(fn.parameters[selected].type),out=width(fn.returns);
        const component=Object.hasOwn(r,'component')?r.component:(out===1?0:-1);
        if(!Number.isInteger(component)||component<0||component>=out)fail('invalid or missing output component');
        const lines=[],cache=new Map();let visits=0;
        function temp(expr){
            if(cache.has(expr))return cache.get(expr);
            if(lines.length>=2048)fail('derivative temporary budget exceeded');
            const id='hs_ad_t'+lines.length;
            lines.push('    float '+id+' = '+expr+';');
            cache.set(expr,id);return id;
        }
        const constant=v=>({v,d:Array(n).fill('0.0')});
        const dual=(v,d)=>({v,d});
        const add=(a,b)=>dual(temp(a.v+' + '+b.v),a.d.map((v,i)=>temp(v+' + '+b.d[i])));
        const sub=(a,b)=>dual(temp(a.v+' - '+b.v),a.d.map((v,i)=>temp(v+' - '+b.d[i])));
        const mul=(a,b)=>dual(temp(a.v+' * '+b.v),a.d.map((v,i)=>temp('('+v+' * '+b.v+') + ('+a.v+' * '+b.d[i]+')')));
        const div=(a,b)=>{
            const v=temp(a.v+' / '+b.v);
            return dual(v,a.d.map((d,i)=>temp('('+d+' - '+v+' * '+b.d[i]+') / '+b.v)));
        };
        const chain=(a,v,s)=>dual(v,a.d.map(d=>temp(d+' * '+s)));
        const sqrt=a=>{const v=temp('sqrt('+a.v+')');return chain(a,v,temp('0.5 / '+v));};
        const dot=(a,b)=>a.map((v,i)=>mul(v,b[i])).reduce(add);
        const unary={
            sin:a=>chain(a,temp('sin('+a.v+')'),temp('cos('+a.v+')')),
            cos:a=>chain(a,temp('cos('+a.v+')'),temp('-sin('+a.v+')')),
            tan:a=>{const v=temp('tan('+a.v+')');return chain(a,v,temp('1.0 + '+v+' * '+v));},
            exp:a=>{const v=temp('exp('+a.v+')');return chain(a,v,v);},
            exp2:a=>{const v=temp('exp2('+a.v+')');return chain(a,v,temp(v+' * 0.6931471805599453'));},
            log:a=>chain(a,temp('log('+a.v+')'),temp('1.0 / '+a.v)),
            log2:a=>chain(a,temp('log2('+a.v+')'),temp('1.0 / ('+a.v+' * 0.6931471805599453)')),
            sqrt,rsqrt:a=>div(constant('1.0'),sqrt(a))
        };
        const binary={
            pow:(a,b)=>{
                const v=temp('pow('+a.v+', '+b.v+')'),log=temp('log('+a.v+')');
                return dual(v,a.d.map((d,i)=>temp(v+' * ('+b.d[i]+' * '+log+' + '+b.v+' * '+d+' / '+a.v+')')));
            },
            atan2:(y,x)=>{
                const v=temp('atan2('+y.v+', '+x.v+')'),q=temp(x.v+' * '+x.v+' + '+y.v+' * '+y.v);
                return dual(v,y.d.map((d,i)=>temp('('+x.v+' * '+d+' - '+y.v+' * '+x.d[i]+') / '+q)));
            }
        };
        const map=(vs,f)=>Array.from({length:Math.max(...vs.map(v=>v.length))},(_,i)=>f(...vs.map(v=>v[v.length===1?0:i])));
        function run(f,values){
            if(!width(f.returns)||f.parameters.some(p=>!width(p.type)))fail('unsupported non-float helper '+f.name);
            const env=new Map(f.parameters.map((p,i)=>[p.name,values[i]]));
            function visit(node){
                if(++visits>8192)fail('derivative AST budget exceeded');
                const unsupported=()=>fail('unsupported operation '+(node.op??node.name??node.kind)+' in '+f.name+' at column '+node.column);
                if(node.kind==='literal'&&node.type!=='bool'){
                    const v=String(node.value);return [constant(/[.eE]/.test(v)?v:v+'.0')];
                }
                if(!width(node.type))unsupported();
                if(node.kind==='variable')return env.get(node.name);
                if(node.kind==='swizzle'){const a=visit(node.args[0]);return node.indices.map(i=>a[i]);}
                if(node.kind==='unary'&&['+','-'].includes(node.op))return visit(node.args[0]).map(a=>node.op==='-'?chain(a,temp('-'+a.v),'-1.0'):a);
                if(node.kind==='binary'&&['+','-','*','/'].includes(node.op))return map(node.args.map(visit),({'+':add,'-':sub,'*':mul,'/':div})[node.op]);
                if(node.kind!=='call')unsupported();
                const vs=node.args.map(visit),op=node.name;
                if(functions.has(op))return run(functions.get(op),vs);
                if(width(op)){const flat=vs.flat();return flat.length===1?Array(width(op)).fill(flat[0]):flat;}
                if(Object.hasOwn(unary,op))return map(vs,unary[op]);
                if(Object.hasOwn(binary,op))return map(vs,binary[op]);
                if(op==='dot')return [dot(...vs)];
                if(op==='length')return [sqrt(dot(vs[0],vs[0]))];
                if(op==='normalize'){const len=sqrt(dot(vs[0],vs[0]));return vs[0].map(a=>div(a,len));}
                if(op==='lerp')return map(vs,(a,b,t)=>add(a,mul(sub(b,a),t)));
                if(op==='cross'){const [a,b]=vs;return [sub(mul(a[1],b[2]),mul(a[2],b[1])),sub(mul(a[2],b[0]),mul(a[0],b[2])),sub(mul(a[0],b[1]),mul(a[1],b[0]))];}
                if(op==='reflect'){const [a,b]=vs,k=mul(constant('2.0'),dot(a,b));return a.map((v,i)=>sub(v,mul(k,b[i])));}
                unsupported();
            }
            return visit(f.ast);
        }
        const inputs=fn.parameters.map((p,i)=>Array.from({length:width(p.type)},(_,j)=>dual('hs_ad_a'+i+(width(p.type)>1?'.'+axes[j]:''),Array.from({length:n},(_,k)=>i===selected&&j===k?'1.0':'0.0'))));
        const result=run(fn,inputs)[component].d;
        const signature=type(n)+' '+r.name+'('+fn.parameters.map((p,i)=>p.type+' hs_ad_a'+i).join(', ')+') {';
        const live=new Set(result);
        const kept=[];
        for(let i=lines.length-1;i>=0;i--){
            const id='hs_ad_t'+i;
            if(!live.has(id))continue;
            kept.push(lines[i]);
            for(const use of lines[i].matchAll(/\bhs_ad_t\d+\b/g))live.add(use[0]);
        }
        kept.reverse();
        const code=[signature,...kept,'    return '+(n===1?result[0]:type(n)+'('+result.join(', ')+')')+';','}'];
        total+=code.join('\n').length;if(total>524288)fail('total derivative output budget exceeded');
        return {request:{...r},code,pointer:'/derivatives/'+index,temporaries:kept.length,constructedTemporaries:lines.length};
    });
}
module.exports={emitDerivatives};
